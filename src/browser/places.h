#pragma once

#include <stdbool.h>
#include <stddef.h>

enum { BROWSER_HISTORY_MAX = 5000 };

/** One remembered page and when it was last visited or bookmarked. */
typedef struct BrowserPlace {
    char *url;
    char *title;
    long long time;
} BrowserPlace;

/** Pages with unique addresses, ordered oldest first. */
typedef struct BrowserPlaceList {
    BrowserPlace *items;
    size_t count;
    size_t capacity;
    size_t limit;
    bool dirty;
} BrowserPlaceList;

/** The browsing history and bookmarks. revision advances with every change to either. */
typedef struct BrowserPlaces {
    BrowserPlaceList history;
    BrowserPlaceList bookmarks;
    unsigned revision;
} BrowserPlaces;

/** Reads the saved history and bookmarks into zeroed places. */
void browser_places_load(BrowserPlaces *places);

/** Writes the lists that have changed since the last successful save. */
bool browser_places_save(BrowserPlaces *places);

/** Releases every record. */
void browser_places_free(BrowserPlaces *places);

/** Records a visit, moving the address to the newest position. title may be empty. */
void browser_places_visit(BrowserPlaces *places, const char *url, const char *title);

/** Updates the title of an address already in the history. */
void browser_places_retitle(BrowserPlaces *places, const char *url, const char *title);

/** Reports whether an address is bookmarked. */
bool browser_places_bookmarked(const BrowserPlaces *places, const char *url);

/** Adds or removes a bookmark, returning false when it could not be added. */
bool browser_places_toggle_bookmark(BrowserPlaces *places, const char *url, const char *title);

/** Removes an address from one of the places lists. */
void browser_places_remove(BrowserPlaces *places, BrowserPlaceList *list, const char *url);

/** Erases the browsing history. */
void browser_places_clear_history(BrowserPlaces *places);

/**
 * Completes a partly typed address from bookmarks, then from the newest history. completion
 * receives the text to show, which starts with typed ignoring ASCII case, and url the address
 * it stands for. A host alone completes to its site. Returns false when nothing matches.
 */
bool browser_places_complete(const BrowserPlaces *places, const char *typed,
                             char *completion, char *url, size_t capacity);

/** Tests whether the title or address contains query, ignoring ASCII case. */
bool browser_place_matches(const BrowserPlace *place, const char *query);
