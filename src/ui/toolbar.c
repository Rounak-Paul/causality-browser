#include "toolbar.h"
#include "widgets.h"

#include <ca_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLACEHOLDER "Search or enter a website"

/* Commands in the address field's context menu, in display order. */
static const char *address_menu[] = {
    "Cut", "Copy", "Paste", "Paste and go", "-", "Select all", "Undo", "Redo",
};

/** Closes the suggestion panel. */
static void close_suggestions(BrowserToolbar *toolbar)
{
    toolbar->suggesting = false;
    toolbar->rows_dirty = false;
    toolbar->selected = -1;
    ca_set_hidden(toolbar->suggestions, true);
}

/** Restores the page address after an edit and releases the field. */
static void revert(BrowserToolbar *toolbar)
{
    close_suggestions(toolbar);
    toolbar->completion[0] = '\0';
    toolbar->typed_length = 0;
    ca_set_text(toolbar->address, toolbar->url);
}

/** Submits text, translating an accepted completion into the address it stands for. */
static void submit(BrowserToolbar *toolbar, const char *text)
{
    if (!*text)
        return;
    if (*toolbar->completion && strcmp(text, toolbar->completion) == 0)
        text = toolbar->completion_url;
    char target[CA_INPUT_TEXT_MAX];
    snprintf(target, sizeof(target), "%s", text);
    close_suggestions(toolbar);
    toolbar->completion[0] = '\0';
    toolbar->on_submit(target, toolbar->data);
}

/** Runs the command a toolbar button stands for. */
static void on_button(Ca_Button *button, void *data)
{
    BrowserToolbar *toolbar = data;
    BrowserCommand command = button == toolbar->back ? BROWSER_COMMAND_BACK
        : button == toolbar->forward ? BROWSER_COMMAND_FORWARD
        : button == toolbar->star ? BROWSER_COMMAND_BOOKMARK
        : button == toolbar->menu ? BROWSER_COMMAND_TOGGLE_MENU
        : toolbar->loading ? BROWSER_COMMAND_STOP : BROWSER_COMMAND_RELOAD;
    toolbar->on_command(command, toolbar->data);
}

/** Completes forward typing and asks for suggestions to be rebuilt. */
static void on_edit(Ca_TextInput *input, void *data)
{
    BrowserToolbar *toolbar = data;
    const char *text = ca_input_text(input);
    size_t length = strlen(text);
    /* One typed character, which may replace a selected completion or the whole field. */
    bool extended = length == 1 ||
        (length > toolbar->typed_length && length - toolbar->typed_length <= 4);
    toolbar->typed_length = length;
    snprintf(toolbar->typed, sizeof(toolbar->typed), "%s", text);
    if (!extended || !browser_places_complete(toolbar->places, text, toolbar->completion,
                                              toolbar->completion_url,
                                              sizeof(toolbar->completion)) ||
        !ca_input_complete(input, toolbar->completion))
        toolbar->completion[0] = '\0';
    else
        /* The field keeps the typed capitalisation, so compare submissions against it. */
        snprintf(toolbar->completion, sizeof(toolbar->completion), "%s", ca_input_text(input));
    toolbar->suggesting = length > 0;
    toolbar->rows_dirty = true;
}

/** Runs a command from the address field's context menu. */
static void on_menu(int item, void *data)
{
    BrowserToolbar *toolbar = data;
    Ca_TextInput *input = toolbar->address;
    switch (item) {
    case 0: ca_input_command(input, CA_INPUT_COMMAND_CUT); break;
    case 1: ca_input_command(input, CA_INPUT_COMMAND_COPY); break;
    case 2: ca_input_command(input, CA_INPUT_COMMAND_PASTE); break;
    case 3:
        ca_input_command(input, CA_INPUT_COMMAND_SELECT_ALL);
        ca_input_command(input, CA_INPUT_COMMAND_PASTE);
        toolbar->completion[0] = '\0';
        submit(toolbar, ca_input_text(input));
        break;
    case 5: ca_input_command(input, CA_INPUT_COMMAND_SELECT_ALL); break;
    case 6: ca_input_command(input, CA_INPUT_COMMAND_UNDO); break;
    case 7: ca_input_command(input, CA_INPUT_COMMAND_REDO); break;
    default: break;
    }
}

/** Focuses the address field before its context menu acts on the selection. */
static void on_menu_open(float local_x, float local_y, float x, float y, void *data)
{
    (void)local_x;
    (void)local_y;
    (void)x;
    (void)y;
    BrowserToolbar *toolbar = data;
    if (!ca_input_is_focused(toolbar->address))
        browser_toolbar_focus(toolbar);
}

/** Opens a clicked suggestion. */
static void on_suggestion(Ca_Button *button, void *data)
{
    (void)button;
    BrowserSuggestion *row = data;
    BrowserToolbar *toolbar = row->toolbar;
    toolbar->completion[0] = '\0';
    submit(toolbar, row->url ? row->url : toolbar->typed);
}

void browser_toolbar_build(BrowserToolbar *toolbar, bool floats)
{
    toolbar->selected = -1;
    ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "dock-lane", .no_hover = floats,
        .position = floats ? CA_POSITION_ABSOLUTE : CA_POSITION_RELATIVE,
        .z_index = floats ? 2 : 0,
    });
    ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "island", .floating = true, .scroll_through = true,
    });
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "island-row"});
    toolbar->back = browser_button(CA_ICON_NF_COD_CHEVRON_LEFT, "tool", "Back",
                                   on_button, toolbar);
    toolbar->forward = browser_button(CA_ICON_NF_COD_CHEVRON_RIGHT, "tool", "Forward",
                                      on_button, toolbar);

    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "address-box"});
    toolbar->site = ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_SEARCH, .style = "site-icon"});
    toolbar->address = ca_input(&(Ca_InputDesc){
        .placeholder = PLACEHOLDER, .style = "address", .on_change = on_edit,
        .change_data = toolbar, .select_on_focus = true,
    });
    ca_context_menu(&(Ca_CtxMenuDesc){
        .items = address_menu,
        .item_count = (int)(sizeof(address_menu) / sizeof(address_menu[0])),
        .on_select = on_menu, .select_data = toolbar,
        .on_open = on_menu_open, .open_data = toolbar,
    });
    toolbar->star = browser_button(CA_ICON_NF_COD_STAR_EMPTY, "tool", "Bookmark this page",
                                   on_button, toolbar);
    toolbar->reload = browser_button(CA_ICON_NF_COD_REFRESH, "tool", NULL, on_button, toolbar);
    toolbar->reload_hint = ca_tooltip_for_widget(toolbar->reload,
                                                 &(Ca_TooltipDesc){.text = "Reload"});
    ca_div_end();

    toolbar->menu_side = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "island-end",
    });
    toolbar->menu = browser_button(CA_ICON_NF_COD_ELLIPSIS, "tool", "Menu", on_button, toolbar);
    ca_div_end();
    ca_div_end();
    toolbar->progress = ca_progress(&(Ca_ProgressDesc){.style = "progress", .hidden = true});
    ca_div_end();
    ca_div_end();
}

void browser_toolbar_build_suggestions(BrowserToolbar *toolbar)
{
    toolbar->suggestions = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "overlay-row", .hidden = true, .no_hover = true,
        .position = CA_POSITION_ABSOLUTE, .z_index = 20,
    });
    toolbar->suggestion_list = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "popover suggestions", .floating = true,
    });
    ca_div_end();
    ca_div_end();
}

void browser_toolbar_set_page(BrowserToolbar *toolbar, const char *url)
{
    snprintf(toolbar->url, sizeof(toolbar->url), "%s", url);
    bool secure = strncmp(url, "https://", 8) == 0;
    bool insecure = strncmp(url, "http://", 7) == 0;
    ca_set_text(toolbar->site, secure ? CA_ICON_NF_COD_LOCK
                : insecure ? CA_ICON_NF_COD_WARNING : CA_ICON_NF_COD_SEARCH);
    ca_set_style(toolbar->site, insecure ? "site-icon insecure" : "site-icon");
    if (!ca_input_is_focused(toolbar->address))
        ca_set_text(toolbar->address, url);
}

void browser_toolbar_set_history(BrowserToolbar *toolbar, bool back, bool forward)
{
    ca_set_disabled(toolbar->back, !back);
    ca_set_disabled(toolbar->forward, !forward);
}

void browser_toolbar_set_loading(BrowserToolbar *toolbar, bool loading, double progress)
{
    if (loading != toolbar->loading) {
        toolbar->loading = loading;
        ca_set_text(toolbar->reload, loading ? CA_ICON_NF_COD_CLOSE : CA_ICON_NF_COD_REFRESH);
        ca_tooltip_set_text(toolbar->reload_hint, loading ? "Stop" : "Reload");
        ca_set_hidden(toolbar->progress, !loading);
    }
    ca_progress_set(toolbar->progress, loading ? (float)progress : 0.0f);
}

void browser_toolbar_set_bookmark(BrowserToolbar *toolbar, bool available, bool bookmarked)
{
    ca_set_disabled(toolbar->star, !available);
    ca_set_text(toolbar->star, bookmarked ? CA_ICON_NF_COD_STAR_FULL : CA_ICON_NF_COD_STAR_EMPTY);
    ca_set_style(toolbar->star, bookmarked ? "tool on" : "tool");
}

void browser_toolbar_set_menu_open(BrowserToolbar *toolbar, bool open)
{
    ca_set_style(toolbar->menu, open ? "tool open" : "tool");
}

void browser_toolbar_focus(BrowserToolbar *toolbar)
{
    ca_input_focus(toolbar->address);
}

bool browser_toolbar_escape(BrowserToolbar *toolbar)
{
    if (!ca_input_is_focused(toolbar->address))
        return false;
    bool edited = toolbar->suggesting || strcmp(ca_input_text(toolbar->address), toolbar->url) != 0;
    revert(toolbar);
    if (edited)
        ca_input_command(toolbar->address, CA_INPUT_COMMAND_SELECT_ALL);
    else
        ca_window_clear_focus(toolbar->window);
    return true;
}

/** Stores a suggestion's address, or marks it as the search row. */
static bool set_row(BrowserToolbar *toolbar, const char *url)
{
    BrowserSuggestion *row = &toolbar->rows[toolbar->row_count];
    free(row->url);
    *row = (BrowserSuggestion){.toolbar = toolbar};
    if (url) {
        size_t length = strlen(url) + 1;
        row->url = malloc(length);
        if (!row->url)
            return false;
        memcpy(row->url, url, length);
    }
    ++toolbar->row_count;
    return true;
}

/** Emits one suggestion row. */
static void build_row(BrowserToolbar *toolbar, size_t index, const char *icon,
                      const char *title, const char *detail)
{
    char key[24];
    snprintf(key, sizeof(key), "suggestion-%zu", index);
    ca_reconcile_key(key);
    ca_btn_begin(&(Ca_BtnDesc){
        .style = (int)index == toolbar->selected ? "suggestion selected" : "suggestion",
        .direction = CA_HORIZONTAL, .on_click = on_suggestion,
        .click_data = &toolbar->rows[index], .skip_keyboard_focus = true,
    });
    ca_text(&(Ca_TextDesc){.text = icon, .style = "menu-icon"});
    ca_text(&(Ca_TextDesc){.text = title, .style = "suggestion-title"});
    ca_text(&(Ca_TextDesc){.text = detail, .style = "suggestion-url"});
    ca_btn_end();
}

/** Rebuilds the panel: the typed search first, then matching bookmarks and history. */
static void build_suggestions(BrowserToolbar *toolbar)
{
    const BrowserPlace *matches[BROWSER_SUGGESTIONS];
    size_t count = 0;
    const BrowserPlaceList *lists[] = {&toolbar->places->bookmarks, &toolbar->places->history};
    for (size_t list = 0; list < 2; ++list) {
        for (size_t i = lists[list]->count; i > 0 && count < BROWSER_SUGGESTIONS; --i) {
            const BrowserPlace *place = &lists[list]->items[i - 1];
            bool listed = false;
            for (size_t m = 0; m < count; ++m)
                listed = listed || strcmp(matches[m]->url, place->url) == 0;
            if (!listed && browser_place_matches(place, toolbar->typed))
                matches[count++] = place;
        }
    }

    toolbar->row_count = 0;
    set_row(toolbar, NULL);
    for (size_t i = 0; i < count; ++i)
        set_row(toolbar, matches[i]->url);
    if (toolbar->selected >= (int)toolbar->row_count)
        toolbar->selected = -1;

    /* The panel opens upward, so rows run toward the field with the typed text nearest it. */
    ca_reconcile_begin(toolbar->suggestion_list);
    for (size_t i = toolbar->row_count; i > 1; --i) {
        const BrowserPlace *place = matches[i - 2];
        char title[CA_LABEL_TEXT_MAX], address[CA_LABEL_TEXT_MAX];
        browser_display_address(place->url, address, sizeof(address));
        browser_copy_label(title, sizeof(title), *place->title ? place->title : address);
        bool bookmarked = browser_places_bookmarked(toolbar->places, place->url);
        build_row(toolbar, i - 1, bookmarked ? CA_ICON_NF_COD_STAR_FULL : CA_ICON_NF_COD_HISTORY,
                  title, address);
    }
    char typed[CA_LABEL_TEXT_MAX];
    browser_copy_label(typed, sizeof(typed), toolbar->typed);
    build_row(toolbar, 0, CA_ICON_NF_COD_SEARCH, typed, "Open or search");
    ca_div_end();
}

/** Moves the highlighted suggestion and shows its address in the field. */
static void step_selection(BrowserToolbar *toolbar, int direction)
{
    int count = (int)toolbar->row_count;
    if (!count)
        return;
    toolbar->selected = toolbar->selected < 0 ? (direction > 0 ? 0 : count - 1)
        : (toolbar->selected + direction + count) % count;
    const char *url = toolbar->rows[toolbar->selected].url;
    toolbar->completion[0] = '\0';
    ca_set_text(toolbar->address, url ? url : toolbar->typed);
    toolbar->rows_dirty = true;
}

void browser_toolbar_tick(BrowserToolbar *toolbar)
{
    if (!ca_input_is_focused(toolbar->address)) {
        if (toolbar->suggesting || toolbar->typed_length)
            revert(toolbar);
        return;
    }
    if (ca_input_key_pressed(toolbar->address, CA_KEY_ENTER) ||
        ca_input_key_pressed(toolbar->address, CA_KEY_KP_ENTER)) {
        submit(toolbar, ca_input_text(toolbar->address));
        return;
    }
    if (toolbar->suggesting) {
        if (ca_input_key_pressed(toolbar->address, CA_KEY_UP))
            step_selection(toolbar, 1);
        else if (ca_input_key_pressed(toolbar->address, CA_KEY_DOWN))
            step_selection(toolbar, -1);
    }
    if (toolbar->rows_dirty) {
        toolbar->rows_dirty = false;
        if (toolbar->suggesting)
            build_suggestions(toolbar);
        ca_set_hidden(toolbar->suggestions, !toolbar->suggesting);
    }
}

void browser_toolbar_destroy(BrowserToolbar *toolbar)
{
    for (size_t i = 0; i <= BROWSER_SUGGESTIONS; ++i) {
        free(toolbar->rows[i].url);
        toolbar->rows[i].url = NULL;
    }
}
