#pragma once

#include "../browser/favicons.h"
#include "../browser/places.h"

#include <causality.h>

enum { BROWSER_START_TILES = 12, BROWSER_START_RECENT = 6 };

typedef struct BrowserStartPage BrowserStartPage;

/** Holds the address a tile or recent row opens. */
typedef struct BrowserStartLink {
    BrowserStartPage *start;
    char *url;
} BrowserStartLink;

/** The page shown for a new tab: search, bookmarks and recently visited sites. */
struct BrowserStartPage {
    BrowserPlaces *places;
    BrowserFavicons *favicons;
    Ca_Div *panel;
    Ca_Div *links;
    Ca_TextInput *search;
    BrowserStartLink items[BROWSER_START_TILES + BROWSER_START_RECENT];
    unsigned revision;
    unsigned icon_revision;
    bool built;
    void (*on_submit)(const char *text, void *data);
    void *data;
};

/** Builds the hidden page into the active container. places, favicons and callbacks must be set. */
void browser_start_page_build(BrowserStartPage *start);

/** Shows or hides the page. */
void browser_start_page_show(BrowserStartPage *start, bool show);

/**
 * Submits the search field on Enter and refreshes the links of a visible page.
 * Call once per frame with the page's current visibility.
 */
void browser_start_page_tick(BrowserStartPage *start, bool visible);

/** Releases link storage. */
void browser_start_page_destroy(BrowserStartPage *start);
