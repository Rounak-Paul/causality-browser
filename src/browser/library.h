#pragma once

#include "places.h"

#include <causality.h>

enum { BROWSER_LIBRARY_ROWS = 100 };

typedef struct BrowserLibrary BrowserLibrary;

/** Holds the address a visible library row refers to. */
typedef struct BrowserLibraryRow {
    BrowserLibrary *library;
    char *url;
} BrowserLibraryRow;

/** A searchable panel over the history and bookmarks. */
struct BrowserLibrary {
    BrowserPlaces *places;
    Ca_Div *panel;
    Ca_Div *list;
    Ca_TextInput *search;
    Ca_Button *bookmarks_tab;
    Ca_Button *history_tab;
    Ca_Button *clear;
    BrowserLibraryRow rows[BROWSER_LIBRARY_ROWS];
    unsigned revision;
    bool history;
    bool open;
    bool dirty;
    bool confirming_clear;
    void (*on_open)(const char *url, void *data);
    void (*on_close)(void *data);
    void *data;
};

/** Builds the hidden panel into the active container. places and callbacks must be set. */
void browser_library_build(BrowserLibrary *library);

/** Shows the history or the bookmarks. */
void browser_library_show(BrowserLibrary *library, bool history);

/** Hides the panel without invoking its close callback. */
void browser_library_hide(BrowserLibrary *library);

/** Refreshes the visible rows after input, search, or data changes. Call once per frame. */
void browser_library_tick(BrowserLibrary *library);

/** Releases row storage. */
void browser_library_destroy(BrowserLibrary *library);
