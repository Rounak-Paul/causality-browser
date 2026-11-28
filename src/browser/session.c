#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "session.h"
#include "../system/data_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define SESSION_FILE "session"
#define SESSION_HEADER "causality-session\t1"

enum { SESSION_BYTES_MAX = 8 * 1024 * 1024, SESSION_PATH_MAX = 4096 };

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
    }
    free(session->tabs);
    free(session->groups);
    *session = (BrowserSession){0};
}

/** Splits the next tab-separated field from *cursor, returning NULL when none remain. */
static char *next_field(char **cursor)
{
    char *field = *cursor;
    if (!field)
        return NULL;
    char *end = strchr(field, '\t');
    if (end)
        *end++ = '\0';
    *cursor = end;
    return field;
}

/** Parses a whole field as a decimal integer within [minimum, maximum]. */
static bool read_number(char **cursor, long minimum, long maximum, long *value)
{
    const char *field = next_field(cursor);
    if (!field || !*field)
        return false;
    char *end;
    *value = strtol(field, &end, 10);
    return !*end && *value >= minimum && *value <= maximum;
}

/** Applies one record line to session, ignoring records that do not parse. */
static void read_record(BrowserSession *session, char *line)
{
    char *cursor = line;
    const char *kind = next_field(&cursor);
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
    } else if (strcmp(kind, "tab") == 0) {
        if (read_number(&cursor, 0, 1, &a) && read_number(&cursor, 0, 1000, &b) &&
            read_number(&cursor, -1, (long)session->group_count - 1, &c)) {
            const char *url = next_field(&cursor);
            if (url && *url &&
                browser_session_add_tab(session, url, cursor, (int)c, (unsigned)b) && a)
                session->active = session->tab_count - 1;
        }
    }
}

bool browser_session_load(BrowserSession *session)
{
    char path[SESSION_PATH_MAX];
    if (!browser_data_path(SESSION_FILE, path, sizeof(path)))
        return false;
    FILE *file = fopen(path, "rb");
    if (!file)
        return false;
    long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    char *text = size > 0 && size <= SESSION_BYTES_MAX && fseek(file, 0, SEEK_SET) == 0
        ? malloc((size_t)size + 1) : NULL;
    bool read = text && fread(text, 1, (size_t)size, file) == (size_t)size;
    fclose(file);
    if (!read) {
        free(text);
        return false;
    }
    text[size] = '\0';

    bool known = false;
    for (char *line = text, *end; (end = strchr(line, '\n')) != NULL; line = end + 1) {
        *end = '\0';
        if (line == text) {
            known = strcmp(line, SESSION_HEADER) == 0;
            if (!known)
                break;
        } else {
            read_record(session, line);
        }
    }
    free(text);
    return known;
}

/** Writes text as one field, replacing the control characters that delimit records. */
static void write_field(FILE *file, const char *text)
{
    for (const unsigned char *byte = (const unsigned char *)text; *byte; ++byte)
        fputc(*byte < ' ' ? ' ' : *byte, file);
}

/** Writes every record of session and reports whether the stream stayed healthy. */
static bool write_records(FILE *file, const BrowserSession *session)
{
    fputs(SESSION_HEADER "\n", file);
    if (session->has_window)
        fprintf(file, "window\t%d\t%d\t%d\t%d\n", session->x, session->y,
                session->width, session->height);
    fprintf(file, "rail\t%d\n", session->expanded);
    for (size_t i = 0; i < session->group_count; ++i) {
        fprintf(file, "group\t%d\t", session->groups[i].collapsed);
        write_field(file, session->groups[i].name);
        fputc('\n', file);
    }
    for (size_t i = 0; i < session->tab_count; ++i) {
        const BrowserSessionTab *tab = &session->tabs[i];
        fprintf(file, "tab\t%d\t%u\t%d\t", i == session->active, tab->zoom, tab->group);
        write_field(file, tab->url);
        fputc('\t', file);
        write_field(file, tab->title);
        fputc('\n', file);
    }
    return !ferror(file);
}

bool browser_session_save(const BrowserSession *session)
{
    char path[SESSION_PATH_MAX];
    char temporary[SESSION_PATH_MAX];
    if (!browser_data_path(SESSION_FILE, path, sizeof(path)) ||
        !browser_data_path(SESSION_FILE ".new", temporary, sizeof(temporary)))
        return false;
    FILE *file = fopen(temporary, "wb");
    if (!file)
        return false;
#ifndef _WIN32
    if (fchmod(fileno(file), S_IRUSR | S_IWUSR) != 0) {
        fclose(file);
        remove(temporary);
        return false;
    }
#endif
    bool written = write_records(file, session);
    written = fclose(file) == 0 && written;
#ifdef _WIN32
    written = written && MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING);
#else
    written = written && rename(temporary, path) == 0;
#endif
    if (!written)
        remove(temporary);
    return written;
}
