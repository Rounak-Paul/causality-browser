#include "library.h"

#include <ca_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Adds a panel button. */
static Ca_Button *panel_button(const char *text, const char *style, Ca_ClickFn click, void *data)
{
    Ca_Button *button = ca_btn_begin(&(Ca_BtnDesc){
        .text = text, .style = style, .on_click = click, .click_data = data,
    });
    ca_btn_end();
    return button;
}

/** Returns the list the panel is showing. */
static BrowserPlaceList *shown_list(BrowserLibrary *library)
{
    return library->history ? &library->places->history : &library->places->bookmarks;
}

/** Restores the clear button's unconfirmed label and visibility. */
static void reset_clear(BrowserLibrary *library)
{
    library->confirming_clear = false;
    ca_set_text(library->clear, "Clear history");
    ca_set_hidden(library->clear, !library->history);
}

void browser_library_show(BrowserLibrary *library, bool history)
{
    library->open = true;
    library->history = history;
    library->dirty = true;
    ca_set_style(library->bookmarks_tab, history ? "theme-choice" : "theme-choice selected");
    ca_set_style(library->history_tab, history ? "theme-choice selected" : "theme-choice");
    ca_set_text(library->search, "");
    reset_clear(library);
    ca_set_hidden(library->panel, false);
    ca_instance_wake();
}

void browser_library_hide(BrowserLibrary *library)
{
    if (!library->open)
        return;
    library->open = false;
    ca_set_hidden(library->panel, true);
}

/** Switches the panel to bookmarks. */
static void on_bookmarks(Ca_Button *button, void *data)
{
    (void)button;
    browser_library_show(data, false);
}

/** Switches the panel to history. */
static void on_history(Ca_Button *button, void *data)
{
    (void)button;
    browser_library_show(data, true);
}

/** Erases the history once the user confirms with a second click. */
static void on_clear(Ca_Button *button, void *data)
{
    BrowserLibrary *library = data;
    if (!library->confirming_clear) {
        library->confirming_clear = true;
        ca_set_text(button, "Click to confirm");
        return;
    }
    browser_places_clear_history(library->places);
    reset_clear(library);
    ca_instance_wake();
}

/** Closes the panel at the user's request. */
static void on_close(Ca_Button *button, void *data)
{
    (void)button;
    BrowserLibrary *library = data;
    browser_library_hide(library);
    library->on_close(library->data);
}

/** Opens a row's address. */
static void on_row(Ca_Button *button, void *data)
{
    (void)button;
    BrowserLibraryRow *row = data;
    if (row->url)
        row->library->on_open(row->url, row->library->data);
}

/** Removes a row's address from the shown list. */
static void on_remove(Ca_Button *button, void *data)
{
    (void)button;
    BrowserLibraryRow *row = data;
    BrowserLibrary *library = row->library;
    if (row->url)
        browser_places_remove(library->places, shown_list(library), row->url);
    ca_instance_wake();
}

/** Notes that the search text changed. */
static void on_search(Ca_TextInput *input, void *data)
{
    (void)input;
    BrowserLibrary *library = data;
    library->dirty = true;
}

/** Copies as much of text as fits without splitting a UTF-8 sequence. */
static void copy_label(char *label, size_t capacity, const char *text)
{
    size_t length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
        while (length && ((unsigned char)text[length] & 0xc0) == 0x80)
            --length;
    }
    memcpy(label, text, length);
    label[length] = '\0';
}

/** Rebuilds the rows matching the search, newest first. */
static void build_rows(BrowserLibrary *library)
{
    const BrowserPlaceList *list = shown_list(library);
    const char *query = ca_input_text(library->search);
    ca_reconcile_begin(library->list);
    size_t shown = 0;
    for (size_t i = list->count; i > 0 && shown < BROWSER_LIBRARY_ROWS; --i) {
        const BrowserPlace *place = &list->items[i - 1];
        if (!browser_place_matches(place, query))
            continue;
        BrowserLibraryRow *row = &library->rows[shown];
        size_t length = strlen(place->url) + 1;
        char *url = malloc(length);
        if (!url)
            break;
        memcpy(url, place->url, length);
        free(row->url);
        *row = (BrowserLibraryRow){.library = library, .url = url};

        char key[24];
        snprintf(key, sizeof(key), "place-%zu", shown++);
        ca_reconcile_key(key);
        ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "library-row"});
        char label[CA_BUTTON_TEXT_MAX];
        copy_label(label, sizeof(label), *place->title ? place->title : place->url);
        Ca_Button *open = panel_button(label, "library-link", on_row, row);
        if (open)
            ca_tooltip_for_widget(open, &(Ca_TooltipDesc){.text = place->url});
        panel_button(CA_ICON_NF_COD_CLOSE, "rail-button tab-close", on_remove, row);
        ca_div_end();
    }
    if (!shown) {
        ca_reconcile_key("empty");
        ca_text(&(Ca_TextDesc){
            .text = *query ? "No matches." : library->history ? "No history yet."
                    : "No bookmarks yet.",
            .style = "menu-heading",
        });
    }
    ca_div_end();
}

void browser_library_build(BrowserLibrary *library)
{
    library->panel = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "library", .hidden = true,
    });
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "library-head"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "menu-segment library-modes"});
    library->bookmarks_tab = panel_button("Bookmarks", "theme-choice", on_bookmarks, library);
    library->history_tab = panel_button("History", "theme-choice", on_history, library);
    ca_div_end();
    library->clear = panel_button("Clear history", "menu-item", on_clear, library);
    panel_button(CA_ICON_NF_COD_CLOSE, "icon-button", on_close, library);
    ca_div_end();
    library->search = ca_input(&(Ca_InputDesc){
        .placeholder = "Search", .style = "library-search",
        .on_change = on_search, .change_data = library,
    });
    library->list = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "library-list"});
    ca_div_end();
    ca_div_end();
}

void browser_library_tick(BrowserLibrary *library)
{
    if (!library->open || (!library->dirty && library->revision == library->places->revision))
        return;
    library->dirty = false;
    library->revision = library->places->revision;
    build_rows(library);
}

void browser_library_destroy(BrowserLibrary *library)
{
    for (size_t i = 0; i < BROWSER_LIBRARY_ROWS; ++i) {
        free(library->rows[i].url);
        library->rows[i].url = NULL;
    }
}
