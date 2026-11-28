#include "library.h"
#include "site_icon.h"
#include "widgets.h"

#include <ca_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/** Returns the list the page is showing. */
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
    ca_set_text(library->title, history ? "History" : "Bookmarks");
    ca_set_style(library->bookmarks_tab, history ? "choice" : "choice selected");
    ca_set_style(library->history_tab, history ? "choice selected" : "choice");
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

/** Switches the page to bookmarks. */
static void on_bookmarks(Ca_Button *button, void *data)
{
    (void)button;
    browser_library_show(data, false);
}

/** Switches the page to history. */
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

/** Closes the page at the user's request. */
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

/** Names the local day of a timestamp relative to today. */
static void day_name(long long when, char *name, size_t capacity)
{
    time_t now = time(NULL), then = (time_t)when;
    struct tm *parts = localtime(&now);
    struct tm today = parts ? *parts : (struct tm){0};
    parts = localtime(&then);
    struct tm day = parts ? *parts : (struct tm){0};
    if (day.tm_year == today.tm_year && day.tm_yday == today.tm_yday)
        snprintf(name, capacity, "Today");
    else if (now - then < 48 * 3600 && day.tm_wday == (today.tm_wday + 6) % 7)
        snprintf(name, capacity, "Yesterday");
    else if (!strftime(name, capacity, "%A, %d %B %Y", &day))
        name[0] = '\0';
}

/** Emits one entry with its icon, title, address, time and remove button. */
static void build_row(BrowserLibrary *library, BrowserLibraryRow *row, const BrowserPlace *place,
                      size_t index)
{
    char key[24], title[CA_LABEL_TEXT_MAX], address[CA_LABEL_TEXT_MAX], clock[8] = "";
    snprintf(key, sizeof(key), "place-%zu", index);
    browser_display_address(place->url, address, sizeof(address));
    browser_copy_label(title, sizeof(title), *place->title ? place->title : address);
    time_t when = (time_t)place->time;
    struct tm *parts = localtime(&when);
    if (library->history && parts)
        strftime(clock, sizeof(clock), "%H:%M", parts);

    ca_reconcile_key(key);
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "link-row"});
    ca_btn_begin(&(Ca_BtnDesc){
        .style = "link", .direction = CA_HORIZONTAL, .on_click = on_row, .click_data = row,
    });
    browser_site_icon(library->favicons, place->url, title, "tab-icon", "tab-glyph");
    ca_text(&(Ca_TextDesc){.text = title, .style = "link-title"});
    ca_text(&(Ca_TextDesc){.text = address, .style = "link-url"});
    ca_text(&(Ca_TextDesc){.text = clock, .style = "link-time"});
    ca_btn_end();
    browser_button(CA_ICON_NF_COD_CLOSE, "tool", "Remove", on_remove, row);
    ca_div_end();
}

/** Rebuilds the rows matching the search, newest first, under a heading for each day. */
static void build_rows(BrowserLibrary *library)
{
    const BrowserPlaceList *list = shown_list(library);
    const char *query = ca_input_text(library->search);
    ca_reconcile_begin(library->list);
    size_t shown = 0;
    char heading[64] = "";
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
        if (library->history) {
            char day[sizeof(heading)];
            day_name(place->time, day, sizeof(day));
            if (strcmp(day, heading) != 0) {
                snprintf(heading, sizeof(heading), "%s", day);
                char key[80];
                snprintf(key, sizeof(key), "day-%s", day);
                ca_reconcile_key(key);
                ca_text(&(Ca_TextDesc){.text = heading, .style = "section"});
            }
        }
        build_row(library, row, place, shown++);
    }
    if (!shown) {
        ca_reconcile_key("empty");
        ca_text(&(Ca_TextDesc){
            .text = *query ? "No matches." : library->history ? "No history yet."
                    : "No bookmarks yet. Use the star in the address bar to add one.",
            .style = "empty",
        });
    }
    ca_div_end();
}

void browser_library_build(BrowserLibrary *library)
{
    library->panel = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "library", .hidden = true,
    });
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "centered"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "column"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "library-head"});
    library->title = ca_text(&(Ca_TextDesc){.text = "History", .style = "library-title"});
    library->clear = browser_button("Clear history", "action", NULL, on_clear, library);
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "segment"});
    library->bookmarks_tab = ca_btn_begin(&(Ca_BtnDesc){
        .text = "Bookmarks", .style = "choice", .on_click = on_bookmarks, .click_data = library,
    });
    ca_btn_end();
    library->history_tab = ca_btn_begin(&(Ca_BtnDesc){
        .text = "History", .style = "choice", .on_click = on_history, .click_data = library,
    });
    ca_btn_end();
    ca_div_end();
    browser_button(CA_ICON_NF_COD_CLOSE, "tool", "Close", on_close, library);
    ca_div_end();
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "search-box"});
    ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_SEARCH, .style = "site-icon"});
    library->search = ca_input(&(Ca_InputDesc){
        .placeholder = "Search", .style = "address",
        .on_change = on_search, .change_data = library,
    });
    ca_div_end();
    library->list = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "entries"});
    ca_div_end();
    ca_div_end();
    ca_div_end();
    ca_div_end();
}

void browser_library_tick(BrowserLibrary *library)
{
    if (!library->open || (!library->dirty && library->revision == library->places->revision &&
                           library->icon_revision == library->favicons->revision))
        return;
    library->dirty = false;
    library->revision = library->places->revision;
    library->icon_revision = library->favicons->revision;
    build_rows(library);
}

void browser_library_destroy(BrowserLibrary *library)
{
    for (size_t i = 0; i < BROWSER_LIBRARY_ROWS; ++i) {
        free(library->rows[i].url);
        library->rows[i].url = NULL;
    }
}
