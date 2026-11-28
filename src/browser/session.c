#include "session.h"
#include "../system/data_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SESSION_FILE "session"
#define SESSION_HEADER "causality-session\t1"

enum { SESSION_BYTES_MAX = 32 * 1024 * 1024 };

static const char base64_digits[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/** Returns a heap copy of text, treating NULL as empty. */
static char *copy_text(const char *text)
{
    const char *source = text ? text : "";
    size_t length = strlen(source) + 1;
    char *copy = malloc(length);
    if (copy)
        memcpy(copy, source, length);
    return copy;
}

bool browser_session_add_group(BrowserSession *session, const char *name, bool collapsed)
{
    BrowserSessionGroup *groups = realloc(session->groups,
                                          (session->group_count + 1) * sizeof(*groups));
    if (!groups)
        return false;
    session->groups = groups;
    BrowserSessionGroup *group = &groups[session->group_count++];
    snprintf(group->name, sizeof(group->name), "%s", name);
    group->collapsed = collapsed;
    return true;
}

bool browser_session_add_tab(BrowserSession *session, const char *url, const char *title,
                             int group, unsigned zoom)
{
    BrowserSessionTab *tabs = realloc(session->tabs, (session->tab_count + 1) * sizeof(*tabs));
    if (!tabs)
        return false;
    session->tabs = tabs;
    BrowserSessionTab tab = {
        .url = copy_text(url), .title = copy_text(title), .group = group, .zoom = zoom,
    };
    if (!tab.url || !tab.title) {
        free(tab.url);
        free(tab.title);
        return false;
    }
    tabs[session->tab_count++] = tab;
    return true;
}

void browser_session_free(BrowserSession *session)
{
    for (size_t i = 0; i < session->tab_count; ++i) {
        free(session->tabs[i].url);
        free(session->tabs[i].title);
        free(session->tabs[i].state);
    }
    free(session->tabs);
    free(session->groups);
    *session = (BrowserSession){0};
}

bool browser_session_set_state(BrowserSession *session, const void *state, size_t size)
{
    if (!session->tab_count || !size || size > BROWSER_PAGE_STATE_MAX)
        return false;
    unsigned char *copy = malloc(size);
    if (!copy)
        return false;
    memcpy(copy, state, size);
    BrowserSessionTab *tab = &session->tabs[session->tab_count - 1];
    free(tab->state);
    tab->state = copy;
    tab->state_size = size;
    return true;
}

/** Decodes padded base64 text onto the last tab, ignoring malformed input. */
static void read_state(BrowserSession *session, const char *text)
{
    size_t length = strlen(text);
    if (!length || length % 4 || length / 4 * 3 > BROWSER_PAGE_STATE_MAX + 2)
        return;
    unsigned char *bytes = malloc(length / 4 * 3);
    if (!bytes)
        return;
    size_t size = 0;
    unsigned value = 0, bits = 0;
    for (size_t i = 0; i < length && text[i] != '='; ++i) {
        const char *digit = strchr(base64_digits, text[i]);
        if (!digit) {
            free(bytes);
            return;
        }
        value = (value << 6 | (unsigned)(digit - base64_digits)) & 0xffffffu;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes[size++] = (unsigned char)(value >> bits);
        }
    }
    browser_session_set_state(session, bytes, size);
    free(bytes);
}

/** Parses a whole field as a decimal integer within [minimum, maximum]. */
static bool read_number(char **cursor, long minimum, long maximum, long *value)
{
    const char *field = browser_data_field(cursor);
    if (!field || !*field)
        return false;
    char *end;
    *value = strtol(field, &end, 10);
    return !*end && *value >= minimum && *value <= maximum;
}

/**
 * Applies one record line to session, ignoring records that do not parse. after_tab reports
 * whether the previous line added a tab, which a state record then belongs to.
 */
static void read_record(BrowserSession *session, char *line, bool *after_tab)
{
    bool follows_tab = *after_tab;
    *after_tab = false;
    char *cursor = line;
    const char *kind = browser_data_field(&cursor);
    long a, b, c, d;
    if (strcmp(kind, "window") == 0) {
        if (read_number(&cursor, -100000, 100000, &a) && read_number(&cursor, -100000, 100000, &b) &&
            read_number(&cursor, 1, 100000, &c) && read_number(&cursor, 1, 100000, &d)) {
            session->x = (int)a;
            session->y = (int)b;
            session->width = (int)c;
            session->height = (int)d;
            session->has_window = true;
        }
    } else if (strcmp(kind, "rail") == 0) {
        if (read_number(&cursor, 0, 1, &a))
            session->expanded = a != 0;
    } else if (strcmp(kind, "group") == 0) {
        if (read_number(&cursor, 0, 1, &a) && cursor && *cursor)
            browser_session_add_group(session, cursor, a != 0);
    } else if (strcmp(kind, "state") == 0) {
        if (follows_tab && cursor)
            read_state(session, cursor);
    } else if (strcmp(kind, "tab") == 0) {
        if (read_number(&cursor, 0, 1, &a) && read_number(&cursor, 0, 1000, &b) &&
            read_number(&cursor, -1, (long)session->group_count - 1, &c)) {
            const char *url = browser_data_field(&cursor);
            *after_tab = url && *url &&
                browser_session_add_tab(session, url, cursor, (int)c, (unsigned)b);
            if (*after_tab && a)
                session->active = session->tab_count - 1;
        }
    }
}

bool browser_session_load(BrowserSession *session)
{
    char *text = browser_data_read(SESSION_FILE, SESSION_BYTES_MAX);
    if (!text)
        return false;

    bool known = false;
    bool after_tab = false;
    for (char *line = text, *end; (end = strchr(line, '\n')) != NULL; line = end + 1) {
        *end = '\0';
        if (line == text) {
            known = strcmp(line, SESSION_HEADER) == 0;
            if (!known)
                break;
        } else {
            read_record(session, line, &after_tab);
        }
    }
    free(text);
    return known;
}

/** Writes bytes as padded base64. */
static void write_base64(FILE *file, const unsigned char *bytes, size_t size)
{
    for (size_t i = 0; i < size; i += 3) {
        unsigned value = (unsigned)bytes[i] << 16;
        if (i + 1 < size) value |= (unsigned)bytes[i + 1] << 8;
        if (i + 2 < size) value |= bytes[i + 2];
        fputc(base64_digits[value >> 18], file);
        fputc(base64_digits[value >> 12 & 63], file);
        fputc(i + 1 < size ? base64_digits[value >> 6 & 63] : '=', file);
        fputc(i + 2 < size ? base64_digits[value & 63] : '=', file);
    }
}

/** Writes every record of a session. */
static bool write_records(FILE *file, const void *data)
{
    const BrowserSession *session = data;
    fputs(SESSION_HEADER "\n", file);
    if (session->has_window)
        fprintf(file, "window\t%d\t%d\t%d\t%d\n", session->x, session->y,
                session->width, session->height);
    fprintf(file, "rail\t%d\n", session->expanded);
    for (size_t i = 0; i < session->group_count; ++i) {
        fprintf(file, "group\t%d\t", session->groups[i].collapsed);
        browser_data_put_field(file, session->groups[i].name);
        fputc('\n', file);
    }
    for (size_t i = 0; i < session->tab_count; ++i) {
        const BrowserSessionTab *tab = &session->tabs[i];
        fprintf(file, "tab\t%d\t%u\t%d\t", i == session->active, tab->zoom, tab->group);
        browser_data_put_field(file, tab->url);
        fputc('\t', file);
        browser_data_put_field(file, tab->title);
        fputc('\n', file);
        if (tab->state) {
            fputs("state\t", file);
            write_base64(file, tab->state, tab->state_size);
            fputc('\n', file);
        }
    }
    return true;
}

bool browser_session_save(const BrowserSession *session)
{
    return browser_data_write(SESSION_FILE, write_records, session);
}
