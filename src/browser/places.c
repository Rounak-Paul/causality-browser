#include "places.h"
#include "../system/data_path.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HISTORY_FILE "history"
#define BOOKMARK_FILE "bookmarks"
#define PLACES_HEADER "causality-places\t1"

enum { PLACES_BYTES_MAX = 32 * 1024 * 1024, BOOKMARK_MAX = 10000 };

/** Returns a heap copy of text. */
static char *copy_text(const char *text)
{
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy)
        memcpy(copy, text, length);
    return copy;
}

/** Returns the index of an address, or the list's count when absent. */
static size_t find(const BrowserPlaceList *list, const char *url)
{
    for (size_t i = list->count; i > 0; --i) {
        if (strcmp(list->items[i - 1].url, url) == 0)
            return i - 1;
    }
    return list->count;
}

/** Frees the record at index and closes the gap. */
static void erase(BrowserPlaceList *list, size_t index)
{
    free(list->items[index].url);
    free(list->items[index].title);
    memmove(list->items + index, list->items + index + 1,
            (list->count - index - 1) * sizeof(*list->items));
    --list->count;
    list->dirty = true;
}

/** Appends a newest record, evicting the oldest when the list is at its limit. */
static bool append(BrowserPlaceList *list, const char *url, const char *title, long long when)
{
    BrowserPlace place = {.url = copy_text(url), .title = copy_text(title), .time = when};
    if (!place.url || !place.title)
        goto failed;
    if (list->count == list->limit)
        erase(list, 0);
    if (list->count == list->capacity) {
        size_t capacity = list->capacity ? list->capacity * 2 : 64;
        BrowserPlace *items = realloc(list->items, capacity * sizeof(*items));
        if (!items)
            goto failed;
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = place;
    list->dirty = true;
    return true;

failed:
    free(place.url);
    free(place.title);
    return false;
}

/** Reads one list, skipping records that do not parse. */
static void load_list(BrowserPlaceList *list, const char *name)
{
    char *text = browser_data_read(name, PLACES_BYTES_MAX);
    if (!text)
        return;
    for (char *line = text, *end; (end = strchr(line, '\n')) != NULL; line = end + 1) {
        *end = '\0';
        if (line == text) {
            if (strcmp(line, PLACES_HEADER) != 0)
                break;
            continue;
        }
        char *cursor = line;
        const char *when = browser_data_field(&cursor);
        const char *url = browser_data_field(&cursor);
        if (url && *url)
            append(list, url, cursor ? cursor : "", strtoll(when, NULL, 10));
    }
    free(text);
    list->dirty = false;
}

/** Writes every record of a list. */
static bool write_list(FILE *file, const void *data)
{
    const BrowserPlaceList *list = data;
    fputs(PLACES_HEADER "\n", file);
    for (size_t i = 0; i < list->count; ++i) {
        fprintf(file, "%lld\t", list->items[i].time);
        browser_data_put_field(file, list->items[i].url);
        fputc('\t', file);
        browser_data_put_field(file, list->items[i].title);
        fputc('\n', file);
    }
    return true;
}

/** Writes a list if it changed. */
static bool save_list(BrowserPlaceList *list, const char *name)
{
    if (list->dirty && browser_data_write(name, write_list, list))
        list->dirty = false;
    return !list->dirty;
}

/** Frees one list's records. */
static void free_list(BrowserPlaceList *list)
{
    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i].url);
        free(list->items[i].title);
    }
    free(list->items);
    *list = (BrowserPlaceList){0};
}

void browser_places_load(BrowserPlaces *places)
{
    places->history.limit = BROWSER_HISTORY_MAX;
    places->bookmarks.limit = BOOKMARK_MAX;
    load_list(&places->history, HISTORY_FILE);
    load_list(&places->bookmarks, BOOKMARK_FILE);
}

bool browser_places_save(BrowserPlaces *places)
{
    bool history = save_list(&places->history, HISTORY_FILE);
    bool bookmarks = save_list(&places->bookmarks, BOOKMARK_FILE);
    return history && bookmarks;
}

void browser_places_free(BrowserPlaces *places)
{
    free_list(&places->history);
    free_list(&places->bookmarks);
}

void browser_places_visit(BrowserPlaces *places, const char *url, const char *title)
{
    BrowserPlaceList *history = &places->history;
    size_t index = find(history, url);
    long long now = (long long)time(NULL);
    if (index < history->count) {
        BrowserPlace place = history->items[index];
        if (*title) {
            char *copy = copy_text(title);
            if (copy) {
                free(place.title);
                place.title = copy;
            }
        }
        place.time = now;
        memmove(history->items + index, history->items + index + 1,
                (history->count - index - 1) * sizeof(*history->items));
        history->items[history->count - 1] = place;
        history->dirty = true;
    } else if (!append(history, url, title, now)) {
        return;
    }
    ++places->revision;
}

void browser_places_retitle(BrowserPlaces *places, const char *url, const char *title)
{
    BrowserPlaceList *history = &places->history;
    size_t index = find(history, url);
    if (index == history->count || !*title || strcmp(history->items[index].title, title) == 0)
        return;
    char *copy = copy_text(title);
    if (!copy)
        return;
    free(history->items[index].title);
    history->items[index].title = copy;
    history->dirty = true;
    ++places->revision;
}

bool browser_places_bookmarked(const BrowserPlaces *places, const char *url)
{
    return find(&places->bookmarks, url) < places->bookmarks.count;
}

bool browser_places_toggle_bookmark(BrowserPlaces *places, const char *url, const char *title)
{
    if (browser_places_bookmarked(places, url)) {
        browser_places_remove(places, &places->bookmarks, url);
        return true;
    }
    if (places->bookmarks.count == places->bookmarks.limit ||
        !append(&places->bookmarks, url, title, (long long)time(NULL)))
        return false;
    ++places->revision;
    return true;
}

void browser_places_remove(BrowserPlaces *places, BrowserPlaceList *list, const char *url)
{
    size_t index = find(list, url);
    if (index < list->count) {
        erase(list, index);
        ++places->revision;
    }
}

void browser_places_clear_history(BrowserPlaces *places)
{
    while (places->history.count)
        erase(&places->history, places->history.count - 1);
    places->history.dirty = true;
    ++places->revision;
}

/** Tests whether text starts with prefix, comparing ASCII letters without regard to case. */
static bool starts_with(const char *text, const char *prefix)
{
    for (; *prefix; ++text, ++prefix) {
        char a = *text, b = *prefix;
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

/** Writes the completion of typed offered by one address, if it offers one. */
static bool complete_from(const char *address, const char *typed, char *completion, char *url,
                          size_t capacity)
{
    const char *scheme = strstr(address, "://");
    if (!scheme)
        return false;
    const char *shown = starts_with(typed, "http") ? address : scheme + 3;
    if (shown != address && starts_with(shown, "www.") && !starts_with(typed, "www."))
        shown += 4;
    if (!starts_with(shown, typed))
        return false;

    const char *host_end = scheme + 3 + strcspn(scheme + 3, "/?#");
    bool site_only = host_end >= shown && strlen(typed) <= (size_t)(host_end - shown);
    size_t length = site_only ? (size_t)(host_end - shown) : strlen(shown);
    size_t url_length = site_only ? (size_t)(host_end - address) : strlen(address);
    if (length >= capacity || url_length + 2 > capacity)
        return false;
    memcpy(completion, shown, length);
    completion[length] = '\0';
    memcpy(url, address, url_length);
    if (site_only)
        url[url_length++] = '/';
    url[url_length] = '\0';
    return true;
}

bool browser_places_complete(const BrowserPlaces *places, const char *typed,
                             char *completion, char *url, size_t capacity)
{
    if (!*typed || strchr(typed, ' '))
        return false;
    const BrowserPlaceList *lists[] = {&places->bookmarks, &places->history};
    for (size_t list = 0; list < sizeof(lists) / sizeof(lists[0]); ++list) {
        for (size_t i = lists[list]->count; i > 0; --i) {
            if (complete_from(lists[list]->items[i - 1].url, typed, completion, url, capacity))
                return true;
        }
    }
    return false;
}

/** Finds query within text, comparing ASCII letters without regard to case. */
static bool contains(const char *text, const char *query)
{
    for (; *text; ++text) {
        size_t i = 0;
        while (query[i] && text[i]) {
            char a = text[i], b = query[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b)
                break;
            ++i;
        }
        if (!query[i])
            return true;
    }
    return !*query;
}

bool browser_place_matches(const BrowserPlace *place, const char *query)
{
    return contains(place->title, query) || contains(place->url, query);
}
