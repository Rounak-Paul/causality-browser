#pragma once

#include "../browser/favicons.h"
#include "../browser/places.h"

#include <causality.h>

enum { BROWSER_LIBRARY_ROWS = 100 };

typedef struct BrowserLibrary BrowserLibrary;

/** Holds the address a visible library row refers to. */
typedef struct BrowserLibraryRow {
    BrowserLibrary *library;
    char *url;
} BrowserLibraryRow;

/** A searchable page over the history and bookmarks. */
struct BrowserLibrary {
    BrowserPlaces *places;
    BrowserFavicons *favicons;
    Ca_Div *panel;
    Ca_Div *list;
    Ca_TextInput *search;
    Ca_Button *bookmarks_tab;
    Ca_Button *history_tab;
    Ca_Button *clear;
    Ca_Label *title;
    BrowserLibraryRow rows[BROWSER_LIBRARY_ROWS];
    unsigned revision;
    unsigned icon_revision;
    bool history;
    bool open;
    bool dirty;
    bool confirming_clear;
    void (*on_open)(const char *url, void *data);
    void (*on_close)(void *data);
    void *data;
};

/** Builds the hidden page into the active container. places, favicons and callbacks must be set. */
void browser_library_build(BrowserLibrary *library);

/** Shows the history or the bookmarks. */
void browser_library_show(BrowserLibrary *library, bool history);

/** Hides the page without invoking its close callback. */
void browser_library_hide(BrowserLibrary *library);

/** Refreshes the visible rows after input, search, or data changes. Call once per frame. */
void browser_library_tick(BrowserLibrary *library);

/** Releases row storage. */
void browser_library_destroy(BrowserLibrary *library);
