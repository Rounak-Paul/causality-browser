#pragma once

#include "../browser/commands.h"
#include "../browser/places.h"

#include <ca_webview.h>
#include <causality_config.h>

enum { BROWSER_SUGGESTIONS = 6 };

typedef struct BrowserToolbar BrowserToolbar;

/** One row of the address suggestions; a search row has no address. */
typedef struct BrowserSuggestion {
    BrowserToolbar *toolbar;
    char *url;
} BrowserSuggestion;

/** The island: navigation, the address field with its suggestions, and load progress. */
struct BrowserToolbar {
    Ca_Window *window;
    BrowserPlaces *places;
    Ca_Div *menu_side;
    Ca_Button *back;
    Ca_Button *forward;
    Ca_Button *reload;
    Ca_Button *star;
    Ca_Button *menu;
    Ca_Tooltip *reload_hint;
    Ca_Label *site;
    Ca_TextInput *address;
    Ca_Progress *progress;
    Ca_Div *suggestions;
    Ca_Div *suggestion_list;
    BrowserSuggestion rows[BROWSER_SUGGESTIONS + 1];
    size_t row_count;
    int selected;
    size_t typed_length;
    char typed[CA_INPUT_TEXT_MAX];
    char completion[CA_INPUT_TEXT_MAX];
    char completion_url[CA_INPUT_TEXT_MAX];
    char url[CA_INPUT_TEXT_MAX];
    bool loading;
    bool suggesting;
    bool rows_dirty;
    BrowserCommandFn on_command;
    void (*on_submit)(const char *text, void *data);
    void *data;
};

/**
 * Builds the island in a lane at the bottom of the active container, floating over the page
 * when floats is set. window, places and callbacks must be set.
 */
void browser_toolbar_build(BrowserToolbar *toolbar, bool floats);

/** Builds the hidden suggestion panel; call after the content it floats above. */
void browser_toolbar_build_suggestions(BrowserToolbar *toolbar);

/** Shows the page's address, "" for the Start Page, unless the user is editing the field. */
void browser_toolbar_set_page(BrowserToolbar *toolbar, const char *url);

/** Enables the history buttons. */
void browser_toolbar_set_history(BrowserToolbar *toolbar, bool back, bool forward);

/** Shows loading state, turning reload into stop, with progress in [0, 1]. */
void browser_toolbar_set_loading(BrowserToolbar *toolbar, bool loading, double progress);

/** Reflects whether the page is bookmarked; an unbookmarkable page disables the star. */
void browser_toolbar_set_bookmark(BrowserToolbar *toolbar, bool available, bool bookmarked);

/** Marks the menu button while its panel is open. */
void browser_toolbar_set_menu_open(BrowserToolbar *toolbar, bool open);

/** Focuses the address field with its text selected. */
void browser_toolbar_focus(BrowserToolbar *toolbar);

/** Closes the suggestions, or abandons an edit. Returns false when there was neither. */
bool browser_toolbar_escape(BrowserToolbar *toolbar);

/** Submits on Enter, follows the arrow keys and refreshes suggestions. Call once per frame. */
void browser_toolbar_tick(BrowserToolbar *toolbar);

/** Releases suggestion storage. */
void browser_toolbar_destroy(BrowserToolbar *toolbar);
