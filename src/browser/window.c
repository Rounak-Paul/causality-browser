#include "window.h"
#include "address.h"
#include "library.h"
#include "passwords.h"
#include "places.h"
#include "session.h"
#include "tabs.h"
#include "../appearance/theme.h"
#include "../chrome/page_overlay.h"
#include "../system/data_path.h"
#include "../system/external_url.h"
#include "../system/notifications.h"
#include "../system/web_platform.h"

#include <ca_icons.h>
#include <ca_webview.h>
#include <causality_config.h>

#ifdef __APPLE__
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BROWSER_NAME "Causality Browser"
#define SEARCH_PLACEHOLDER "Search or enter a website"

#if defined(_WIN32)
static const char webview_unavailable[] =
    "A WebView2-enabled build and the Microsoft Edge WebView2 Runtime are required.";
#elif defined(__linux__)
static const char webview_unavailable[] =
    "A WebKitGTK-enabled build and an X11 or XWayland session are required.";
#else
static const char webview_unavailable[] = "The native WebView is unavailable.";
#endif

#define SESSION_COOKIE_FILE "session-cookies"

/* Changes are written together after this pause, so busy pages cost one write per interval. */
static const double session_save_delay = 2.0;

enum { WINDOW_MIN_WIDTH = 480, WINDOW_MIN_HEIGHT = 360 };

/* Commands in the address field's context menu, in display order. */
static const char *address_menu[] = {
    "Cut", "Copy", "Paste", "Paste and go", "-", "Select all", "Undo", "Redo",
};

static const int zoom_levels[] = {50, 67, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};

/** Owns one window's retained chrome, theme, and WebView state. */
typedef struct BrowserWindow {
    Ca_Window *window;
    BrowserPageOverlay *overlay;
    Ca_Stylesheet *stylesheet;
    BrowserTabs tabs;
    Ca_Div *content;
    Ca_Div *dock_panel;
    Ca_Div *main;
    Ca_Div *page_surface;
    Ca_Div *start;
    Ca_Div *menu;
    Ca_TextInput *address;
    Ca_TextInput *start_search;
    Ca_Button *back;
    Ca_Button *forward;
    Ca_Button *address_action;
    Ca_Tooltip *address_tooltip;
    Ca_Button *menu_toggle;
    Ca_Button *copy_address;
    Ca_Button *zoom_out;
    Ca_Button *zoom_value;
    Ca_Button *zoom_in;
    Ca_Button *theme_choices[BROWSER_THEME_COUNT];
    Ca_Button *reset_permissions;
    Ca_Button *forget_passwords;
    Ca_Button *bookmark;
    BrowserPlaces places;
    BrowserLibrary library;
    BrowserPasswords passwords;
    bool confirming_forget;
    size_t typed_length;
    char completion[CA_INPUT_TEXT_MAX];
    char completion_url[CA_INPUT_TEXT_MAX];
    Ca_Label *status;
    BrowserSession restored;
    char application_name[128];
    char cookie_path[4096];
    double save_deadline;
    int rect[4];
    BrowserTheme theme;
    BrowserTheme requested_theme;
    size_t zoom;
    bool menu_open;
    bool compact_menu;
    bool showing_start;
    bool address_edited;
    bool loading;
    bool content_hidden;
    bool page_overlap;
} BrowserWindow;

/** Returns the classes for a theme choice in its current selection state. */
static const char *theme_choice_style(BrowserTheme choice, BrowserTheme active)
{
    return choice == active ? "theme-choice selected" : "theme-choice";
}

/** Applies a requested palette to the retained UI and saves the selection. */
static void apply_theme(BrowserWindow *browser)
{
    BrowserTheme theme = browser->requested_theme;
    uint32_t canvas;
    Ca_Stylesheet *stylesheet = browser_theme_create(theme, &canvas);
    if (!stylesheet) {
        browser->requested_theme = browser->theme;
        fputs("Could not change the browser theme.\n", stderr);
        return;
    }

    ca_instance_set_stylesheet(ca_window_instance(browser->window), stylesheet);
    ca_window_set_canvas_color(browser->window, canvas);
    ca_css_destroy(browser->stylesheet);
    browser->stylesheet = stylesheet;
    browser->theme = theme;
    for (BrowserTheme choice = 0; choice < BROWSER_THEME_COUNT; ++choice) {
        Ca_Button *button = browser->theme_choices[choice];
        if (button)
            ca_set_style(button, theme_choice_style(choice, theme));
    }
    if (!browser_theme_save(theme))
        fputs("Could not save the browser theme preference.\n", stderr);
}

/** Shows a load or address error above the browsing area. */
static void show_status(BrowserWindow *browser, const char *message)
{
    if (browser->status) {
        ca_set_text(browser->status, message);
        ca_set_hidden(browser->status, !*message);
    }
}

/** Tests a main-frame address before navigation or copying it from the page. */
static bool allow_navigation(Ca_WebView *page, const char *url, void *data)
{
    (void)page;
    (void)data;
    if (!url)
        return false;
    if (strcmp(url, BROWSER_START_URL) == 0)
        return true;
    if (strncmp(url, "blob:https://", 13) == 0 || strncmp(url, "blob:http://", 12) == 0)
        return true;

    char resolved[CA_INPUT_TEXT_MAX];
    return browser_address_resolve(url, resolved, sizeof(resolved)) &&
           strcmp(resolved, url) == 0;
}

/** Returns the active tab's native page, if one is available. */
static Ca_WebView *current_page(const BrowserWindow *browser)
{
    return browser->tabs.active ? browser->tabs.active->view : NULL;
}

/** Sets the address field's trailing action for the current editing and load state. */
static void update_address_action(BrowserWindow *browser)
{
    if (!browser->address_action)
        return;

    bool go = browser->address_edited || (browser->showing_start && !browser->loading);
    const char *icon = go ? CA_ICON_NF_COD_ARROW_RIGHT
        : browser->loading ? CA_ICON_NF_COD_CLOSE : CA_ICON_NF_COD_REFRESH;
    const char *hint = go ? "Go" : browser->loading ? "Stop loading" : "Reload page";
    ca_set_text(browser->address_action, icon);
    if (browser->address_tooltip)
        ca_tooltip_set_text(browser->address_tooltip, hint);
}

/** Closes the history and bookmarks panel and returns to the page. */
static void close_library(BrowserWindow *browser)
{
    browser_library_hide(&browser->library);
    ca_set_hidden(browser->page_surface, false);
}

/** Replaces the page with the history or bookmarks panel. */
static void open_library(BrowserWindow *browser, bool history)
{
    if (!browser->library.panel || !browser->tabs.active)
        return;
    browser_tabs_reveal_page(&browser->tabs);
    ca_webview_blur(browser->tabs.active->view);
    ca_set_hidden(browser->page_surface, true);
    browser_library_show(&browser->library, history);
}

/** Returns the active tab's address when it is a page that can be remembered. */
static const char *rememberable_url(const BrowserWindow *browser)
{
    const BrowserTab *tab = browser->tabs.active;
    const char *url = tab && !tab->start ? browser_tab_url(tab) : "";
    return strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0 ? url : "";
}

/** Labels the bookmark command for the active page. */
static void update_bookmark_command(BrowserWindow *browser)
{
    if (!browser->bookmark)
        return;
    const char *url = rememberable_url(browser);
    ca_set_disabled(browser->bookmark, !*url);
    ca_set_text(browser->bookmark, *url && browser_places_bookmarked(&browser->places, url)
                ? CA_ICON_NF_COD_STAR_FULL "   Remove bookmark"
                : CA_ICON_NF_COD_STAR_EMPTY "   Bookmark this page");
}

/** Adds or removes a bookmark for the active page. */
static void toggle_bookmark(BrowserWindow *browser)
{
    const char *url = rememberable_url(browser);
    if (!*url)
        return;
    const char *title = browser->tabs.active->title ? browser->tabs.active->title : "";
    bool added = !browser_places_bookmarked(&browser->places, url);
    if (!browser_places_toggle_bookmark(&browser->places, url, title))
        show_status(browser, "The bookmark could not be added.");
    else
        show_status(browser, added ? "Bookmarked." : "Bookmark removed.");
    update_bookmark_command(browser);
}

/** Swaps the start surface and page frame while keeping the native view alive. */
static void show_start(BrowserWindow *browser, bool show)
{
    browser->showing_start = show;
    if (browser->start)
        ca_set_hidden(browser->start, !show);
    browser_tabs_show_start(&browser->tabs, show);
    update_address_action(browser);
}

/** Keeps the menu and native WebView in separate layout regions. */
static void update_menu_layout(BrowserWindow *browser)
{
    int width = 0;
    float rail_width = 0;
    if (browser->menu_open) {
        ca_window_get_rect(browser->window, NULL, NULL, &width, NULL);
        ca_div_screen_rect(browser->tabs.rail_slot, NULL, NULL, &rail_width, NULL);
    }
    bool compact = browser->menu_open && (float)width - rail_width < 566.0f;
    if (compact == browser->compact_menu)
        return;

    browser->compact_menu = compact;
    if (browser->main)
        ca_set_hidden(browser->main, compact);
    ca_set_style(browser->menu, compact ? "app-menu compact" : "app-menu");
}

/** Shows or closes the browser menu and updates its toolbar button. */
static void set_menu_open(BrowserWindow *browser, bool open)
{
    if (!browser->menu || browser->menu_open == open)
        return;
    browser->menu_open = open;
    if (open)
        update_bookmark_command(browser);
    if (!open && browser->forget_passwords) {
        browser->confirming_forget = false;
        ca_set_text(browser->forget_passwords, CA_ICON_NF_COD_KEY "   Forget saved passwords");
    }
    ca_set_hidden(browser->menu, !open);
    ca_set_style(browser->menu_toggle, open ? "icon-button menu-toggle selected" : "icon-button menu-toggle");
    if (!open && browser->copy_address)
        ca_set_text(browser->copy_address, CA_ICON_NF_COD_LINK "   Copy page address");
    if (!open && browser->reset_permissions)
        ca_set_text(browser->reset_permissions, CA_ICON_NF_COD_SHIELD "   Reset site permissions");
    update_menu_layout(browser);
}

/** Sets page commands that depend on a loaded document. */
static void update_page_commands(BrowserWindow *browser, const char *url)
{
    bool has_address = *url && strcmp(url, BROWSER_START_URL) != 0;
    if (browser->copy_address) {
        ca_set_disabled(browser->copy_address, !has_address);
        ca_set_text(browser->copy_address, CA_ICON_NF_COD_LINK "   Copy page address");
    }
}

/** Shows a download's progress using the saved file's name. */
static void show_download(BrowserWindow *browser, const char *action, const char *path)
{
    const char *name = strrchr(path, '/');
    char message[512];
    snprintf(message, sizeof(message), "%s %s", action, name ? name + 1 : path);
    show_status(browser, message);
}

/** Records visits and page titles in the history. */
static void record_history(BrowserWindow *browser, const Ca_WebViewEvent *event)
{
    if (strncmp(event->url, "http://", 7) != 0 && strncmp(event->url, "https://", 8) != 0)
        return;
    if (event->type == CA_WEBVIEW_EVENT_LOAD_FINISHED ||
        (event->type == CA_WEBVIEW_EVENT_URL_CHANGED && !event->loading))
        browser_places_visit(&browser->places, event->url, event->title);
    else if (event->type == CA_WEBVIEW_EVENT_TITLE_CHANGED && !event->loading)
        browser_places_retitle(&browser->places, event->url, event->title);
}

/** Posts a page's notification, tagged so that activating it returns to the tab. */
static void show_notification(const BrowserTab *tab, const Ca_WebViewNotification *notification)
{
    char token[sizeof(tab->key) + 24];
    snprintf(token, sizeof(token), "%s %llu", tab->key, (unsigned long long)notification->id);
    browser_notifications_show(token, notification->title, notification->origin,
                               notification->body);
}

/** Selects the tab behind an activated notification and tells its page. */
static void on_notification_activated(const char *token, void *data)
{
    BrowserWindow *browser = data;
    char key[sizeof(((BrowserTab *)0)->key)];
    const char *separator = strchr(token, ' ');
    if (!separator || (size_t)(separator - token) >= sizeof(key))
        return;
    memcpy(key, token, (size_t)(separator - token));
    key[separator - token] = '\0';
    BrowserTab *tab = browser_tabs_find(&browser->tabs, key);
    if (!tab)
        return;
    close_library(browser);
    browser_tabs_show(tab);
    ca_webview_notification_clicked(tab->view, strtoull(separator + 1, NULL, 10));
}

/** Projects native browser events into the chrome without rebuilding the page. */
static void on_page_event(BrowserTab *tab, const Ca_WebViewEvent *event, void *data)
{
    BrowserWindow *browser = data;
    record_history(browser, event);
    switch (event->type) {
    case CA_WEBVIEW_EVENT_ISOLATED_MESSAGE:
        browser_passwords_receive(&browser->passwords, tab->view, event->origin, event->detail);
        return;
    case CA_WEBVIEW_EVENT_NOTIFICATION:
        show_notification(tab, event->notification);
        return;
    case CA_WEBVIEW_EVENT_DOWNLOAD_STARTED:
        show_download(browser, "Downloading", event->detail);
        return;
    case CA_WEBVIEW_EVENT_DOWNLOAD_FINISHED:
        show_download(browser, "Saved to Downloads:", event->detail);
        return;
    case CA_WEBVIEW_EVENT_DOWNLOAD_FAILED:
        show_status(browser, *event->detail ? event->detail : "The download failed.");
        return;
    case CA_WEBVIEW_EVENT_EXTERNAL_URL:
        if (!browser_external_url_open(event->detail))
            show_status(browser, "This link cannot be opened.");
        return;
    default:
        break;
    }

    if (tab != browser->tabs.active)
        return;
    if (browser->loading != event->loading) {
        browser->loading = event->loading;
        update_address_action(browser);
    }

    switch (event->type) {
    case CA_WEBVIEW_EVENT_URL_CHANGED: {
        bool at_start = browser->tabs.active->start;
        if (*event->url)
            show_start(browser, at_start);
        if (browser->address && !ca_input_is_focused(browser->address)) {
            ca_set_text(browser->address, at_start ? "" : event->url);
            browser->address_edited = false;
            update_address_action(browser);
        }
        update_page_commands(browser, event->url);
        update_bookmark_command(browser);
        break;
    }
    case CA_WEBVIEW_EVENT_TITLE_CHANGED:
        ca_window_set_title(browser->window, *event->title ? event->title : BROWSER_NAME);
        break;
    case CA_WEBVIEW_EVENT_HISTORY_CHANGED:
        if (browser->back) ca_set_disabled(browser->back, !event->can_go_back);
        if (browser->forward) ca_set_disabled(browser->forward, !event->can_go_forward);
        break;
    case CA_WEBVIEW_EVENT_LOAD_STARTED:
        show_status(browser, "");
        break;
    case CA_WEBVIEW_EVENT_LOAD_FINISHED:
        show_status(browser, "");
        break;
    case CA_WEBVIEW_EVENT_LOAD_FAILED:
        show_status(browser, *event->detail ? event->detail : "The page could not load.");
        break;
    case CA_WEBVIEW_EVENT_PROCESS_TERMINATED:
        show_status(browser, "The page process exited. Reload to try again.");
        break;
    default:
        break;
    }
}

/** Forwards tab-creation failures to the window's status line. */
static void on_tab_error(const char *message, void *data)
{
    show_status(data, message);
}

/** Opens the address or search query from the given input. */
static void submit_address(BrowserWindow *browser, const char *text)
{
    if (!current_page(browser) || !text || !*text)
        return;

    /* An accepted completion stands for the remembered address, including its scheme. */
    if (*browser->completion && strcmp(text, browser->completion) == 0)
        text = browser->completion_url;

    char url[CA_INPUT_TEXT_MAX];
    if (!browser_address_or_search(text, url, sizeof(url)) ||
        !ca_webview_load_url(current_page(browser), url)) {
        show_status(browser, "Enter a web address or a shorter search query.");
        return;
    }

    close_library(browser);
    ca_set_text(browser->address, url);
    if (browser->start_search)
        ca_set_text(browser->start_search, "");
    browser->address_edited = false;
    set_menu_open(browser, false);
    show_start(browser, false);
    ca_window_clear_focus(browser->window);
    ca_webview_focus(current_page(browser));
}

/** Focuses the Causality address field and selects its contents. */
static void focus_address(BrowserWindow *browser)
{
    if (current_page(browser) && browser->address) {
        browser_tabs_reveal_page(&browser->tabs);
        ca_webview_blur(current_page(browser));
        ca_input_focus(browser->address);
    }
}

/** Syncs the rounded native viewport and dock cutout with the Causality layout. */
static void update_chrome(BrowserWindow *browser)
{
    if (!browser->overlay)
        return;

    BrowserSurfaceRect page = {.radius = 14.0f};
    BrowserSurfaceRect dock = {0};
    if (!browser->content_hidden && !browser->compact_menu && !browser->showing_start &&
        !browser->library.open && current_page(browser)) {
        ca_div_screen_rect(browser->page_surface, &page.x, &page.y, &page.width, &page.height);
    }
    if (browser->page_overlap && !browser->content_hidden) {
        ca_div_screen_rect(browser->dock_panel, &dock.x, &dock.y, &dock.width, &dock.height);
        dock.radius = dock.height * 0.5f;
    }
    browser_page_overlay_update(browser->overlay, page.width > 0.0f && page.height > 0.0f ? &page : NULL,
                                dock.width > 0.0f && dock.height > 0.0f ? &dock : NULL);
}

/** Returns the wall clock in seconds. */
static double now_seconds(void)
{
    struct timespec now;
    return timespec_get(&now, TIME_UTC) ? (double)now.tv_sec + (double)now.tv_nsec * 1e-9 : 0.0;
}

/** Writes the window and tab state, and asks the engine's session cookies to follow. */
static void save_session(BrowserWindow *browser, bool wait_for_cookies)
{
    if (!browser_places_save(&browser->places))
        fputs("Could not save the history and bookmarks.\n", stderr);
    if (!browser->tabs.active)
        return;
    BrowserSession session = {
        .x = browser->rect[0], .y = browser->rect[1],
        .width = browser->rect[2], .height = browser->rect[3],
        .has_window = browser->rect[2] > 0 && browser->rect[3] > 0,
    };
    if (!browser_tabs_snapshot(&browser->tabs, &session) || !browser_session_save(&session))
        fputs("Could not save the browsing session.\n", stderr);
    browser_session_free(&session);
    if (*browser->cookie_path)
        browser_session_cookies_save(browser->cookie_path, wait_for_cookies);
}

/** Saves the session shortly after the window or its tabs change. */
static void schedule_session_save(BrowserWindow *browser)
{
    int rect[4];
    ca_window_get_rect(browser->window, &rect[0], &rect[1], &rect[2], &rect[3]);
    bool moved = memcmp(rect, browser->rect, sizeof(rect)) != 0;
    memcpy(browser->rect, rect, sizeof(rect));
    double now = now_seconds();
    bool changed = browser->tabs.changed || browser->places.history.dirty ||
                   browser->places.bookmarks.dirty;
    if ((moved || changed) && browser->save_deadline == 0.0) {
        browser->save_deadline = now + session_save_delay;
        ca_instance_request_frame_after(ca_window_instance(browser->window), session_save_delay);
    }
    browser->tabs.changed = false;
    if (browser->save_deadline == 0.0)
        return;
    double remaining = browser->save_deadline - now;
    if (remaining <= 0.0 || remaining > session_save_delay) {
        browser->save_deadline = 0.0;
        save_session(browser, false);
    } else {
        ca_instance_request_frame_after(ca_window_instance(browser->window), remaining);
    }
}

/** Applies pending changes and submits the focused search field on Enter. */
static void on_frame(void *data)
{
    BrowserWindow *browser = data;
    browser_tabs_tick(&browser->tabs);
    if (browser->content_hidden != browser->tabs.full_width) {
        browser->content_hidden = browser->tabs.full_width;
        ca_set_hidden(browser->content, browser->content_hidden);
    }
    if (browser->requested_theme != browser->theme)
        apply_theme(browser);
    if (browser->menu_open)
        update_menu_layout(browser);

    if (!ca_input_is_focused(browser->address)) {
        browser->typed_length = 0;
        browser->completion[0] = '\0';
    }

    Ca_TextInput *input = ca_input_is_focused(browser->address) ? browser->address
        : ca_input_is_focused(browser->start_search) ? browser->start_search : NULL;
    if (input && (ca_input_key_pressed(input, CA_KEY_ENTER) ||
                  ca_input_key_pressed(input, CA_KEY_KP_ENTER))) {
        submit_address(browser, ca_input_text(input));
    }
    browser_library_tick(&browser->library);
    update_chrome(browser);
    schedule_session_save(browser);
}

/** Handles browser shortcuts received by the Causality window. */
static void on_key(const Ca_Event *event, void *data)
{
    BrowserWindow *browser = data;
    if (event->window != browser->window || event->key.action != CA_PRESS)
        return;

    if (event->key.key == CA_KEY_ESCAPE && browser->menu_open) {
        set_menu_open(browser, false);
        return;
    }
    if (event->key.key == CA_KEY_ESCAPE && browser->library.open) {
        close_library(browser);
        return;
    }
#ifdef __APPLE__
    const int shortcut = CA_MOD_SUPER;
#else
    const int shortcut = CA_MOD_CONTROL;
#endif
    if ((event->key.mods & (CA_MOD_CONTROL | CA_MOD_SUPER | CA_MOD_ALT | CA_MOD_SHIFT)) != shortcut)
        return;

    if (event->key.key == CA_KEY_T) {
        browser_tabs_new(&browser->tabs);
    } else if (event->key.key == CA_KEY_W) {
        browser_tabs_close_active(&browser->tabs);
    } else if (event->key.key == CA_KEY_L) {
        set_menu_open(browser, false);
        focus_address(browser);
    } else if (event->key.key == CA_KEY_R && current_page(browser) && !browser->showing_start) {
        browser_tab_reload(browser->tabs.active);
    } else if (event->key.key == CA_KEY_D) {
        toggle_bookmark(browser);
    } else if (event->key.key == CA_KEY_Y) {
        set_menu_open(browser, false);
        open_library(browser, true);
    }
}

/** Switches the trailing action to Go and completes forward typing from remembered pages. */
static void on_address_edit(Ca_TextInput *input, void *data)
{
    BrowserWindow *browser = data;
    const char *text = ca_input_text(input);
    size_t length = strlen(text);
    /* One typed character, which may replace a selected completion or the whole field. */
    bool extended = length == 1 ||
        (length > browser->typed_length && length - browser->typed_length <= 4);
    browser->typed_length = length;
    if (!extended || !browser_places_complete(&browser->places, text, browser->completion,
                                              browser->completion_url,
                                              sizeof(browser->completion)) ||
        !ca_input_complete(input, browser->completion))
        browser->completion[0] = '\0';
    else
        /* The field keeps the typed capitalisation, so compare submissions against it. */
        snprintf(browser->completion, sizeof(browser->completion), "%s", ca_input_text(input));
    browser->address_edited = true;
    update_address_action(browser);
}

/** Runs a command from the address field's context menu. */
static void on_address_menu(int item, void *data)
{
    BrowserWindow *browser = data;
    Ca_TextInput *input = browser->address;
    switch (item) {
    case 0: ca_input_command(input, CA_INPUT_COMMAND_CUT); break;
    case 1: ca_input_command(input, CA_INPUT_COMMAND_COPY); break;
    case 2: ca_input_command(input, CA_INPUT_COMMAND_PASTE); break;
    case 3:
        ca_input_command(input, CA_INPUT_COMMAND_SELECT_ALL);
        ca_input_command(input, CA_INPUT_COMMAND_PASTE);
        browser->completion[0] = '\0';
        submit_address(browser, ca_input_text(input));
        break;
    case 5: ca_input_command(input, CA_INPUT_COMMAND_SELECT_ALL); break;
    case 6: ca_input_command(input, CA_INPUT_COMMAND_UNDO); break;
    case 7: ca_input_command(input, CA_INPUT_COMMAND_REDO); break;
    default: break;
    }
}

/** Focuses the address field before its context menu acts on the selection. */
static void on_address_menu_open(float local_x, float local_y, float x, float y, void *data)
{
    (void)local_x;
    (void)local_y;
    (void)x;
    (void)y;
    BrowserWindow *browser = data;
    if (!ca_input_is_focused(browser->address))
        focus_address(browser);
}

/** Traverses to the preceding page in this WebView's history. */
static void on_back(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    close_library(browser);
    ca_webview_go_back(current_page(browser));
}

/** Traverses to the next page in this WebView's history. */
static void on_forward(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    close_library(browser);
    ca_webview_go_forward(current_page(browser));
}

/** Submits an edited address, stops a load, or reloads the current page. */
static void on_address_action(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    if (browser->address_edited || (browser->showing_start && !browser->loading)) {
        if (*ca_input_text(browser->address))
            submit_address(browser, ca_input_text(browser->address));
        else
            focus_address(browser);
    } else if (browser->loading) {
        ca_webview_stop(current_page(browser));
        browser->loading = false;
        browser->tabs.active->loading = false;
        update_address_action(browser);
    } else {
        browser_tab_reload(browser->tabs.active);
    }
}

/** Submits the native Start Page's search field. */
static void on_start_search(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    submit_address(browser, ca_input_text(browser->start_search));
}

/** Toggles the browser menu from its toolbar button. */
static void on_menu_toggle(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    set_menu_open(browser, !browser->menu_open);
}

/** Opens the Start Page through WebView history, preserving Back and Forward. */
static void on_home(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    set_menu_open(browser, false);
    close_library(browser);
    if (!browser->showing_start && !ca_webview_load_url(current_page(browser), BROWSER_START_URL))
        show_status(browser, "The Start Page could not open.");
}

/** Copies the current page address and confirms the action in the menu. */
static void on_copy_address(Ca_Button *button, void *data)
{
    BrowserWindow *browser = data;
    const char *url = ca_webview_url(current_page(browser));
    if (*url && strcmp(url, BROWSER_START_URL) != 0) {
        ca_clipboard_set_text(browser->window, url);
        ca_set_text(button, CA_ICON_NF_COD_CHECK "   Address copied");
    }
}

/** Forgets approved camera and microphone access and confirms the action in the menu. */
static void on_reset_permissions(Ca_Button *button, void *data)
{
    (void)data;
    ca_webview_forget_permissions();
    ca_set_text(button, CA_ICON_NF_COD_CHECK "   Permissions reset");
}

/** Toggles the active page's bookmark from the menu. */
static void on_bookmark(Ca_Button *button, void *data)
{
    (void)button;
    toggle_bookmark(data);
}

/** Opens the bookmarks panel from the menu. */
static void on_show_bookmarks(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    set_menu_open(browser, false);
    open_library(browser, false);
}

/** Opens the history panel from the menu. */
static void on_show_history(Ca_Button *button, void *data)
{
    (void)button;
    BrowserWindow *browser = data;
    set_menu_open(browser, false);
    open_library(browser, true);
}

/** Removes every saved password once the user confirms with a second click. */
static void on_forget_passwords(Ca_Button *button, void *data)
{
    BrowserWindow *browser = data;
    if (!browser->confirming_forget) {
        browser->confirming_forget = true;
        ca_set_text(button, CA_ICON_NF_COD_KEY "   Click to remove all");
        return;
    }
    browser->confirming_forget = false;
    ca_set_text(button, browser_credentials_clear()
                ? CA_ICON_NF_COD_CHECK "   Passwords removed"
                : CA_ICON_NF_COD_KEY "   Could not remove passwords");
}

/** Opens a library entry in the active tab. */
static void on_library_open(const char *url, void *data)
{
    submit_address(data, url);
}

/** Returns to the page after the library closes itself. */
static void on_library_close(void *data)
{
    close_library(data);
}

/** Applies a page zoom level and updates its menu controls. */
static void set_zoom(BrowserWindow *browser, size_t level)
{
    const size_t count = sizeof(zoom_levels) / sizeof(zoom_levels[0]);
    if (level >= count)
        level = BROWSER_DEFAULT_ZOOM;
    browser->zoom = level;
    if (browser->tabs.active && browser->tabs.active->zoom != level) {
        browser->tabs.active->zoom = level;
        browser->tabs.changed = true;
    }
    ca_webview_set_zoom(current_page(browser), zoom_levels[level] / 100.0);

    char label[16];
    snprintf(label, sizeof(label), "%d%%", zoom_levels[level]);
    if (browser->zoom_value) ca_set_text(browser->zoom_value, label);
    if (browser->zoom_out) ca_set_disabled(browser->zoom_out, level == 0);
    if (browser->zoom_in) ca_set_disabled(browser->zoom_in, level == count - 1);
}

/** Moves down one zoom level, resets to 100 percent, or moves up one level. */
static void on_zoom(Ca_Button *button, void *data)
{
    BrowserWindow *browser = data;
    if (button == browser->zoom_value)
        set_zoom(browser, BROWSER_DEFAULT_ZOOM);
    else if (button == browser->zoom_in)
        set_zoom(browser, browser->zoom + 1);
    else if (browser->zoom > 0)
        set_zoom(browser, browser->zoom - 1);
}

/** Moves a newly created native page into the window's page layer. */
static void on_page_added(void *data)
{
    BrowserWindow *browser = data;
    browser_page_overlay_sync_pages(browser->overlay);
}

/** Projects the selected tab's retained navigation state into the browser chrome. */
static void on_tab_select(void *data)
{
    BrowserWindow *browser = data;
    BrowserTab *tab = browser->tabs.active;
    const char *url = browser_tab_url(tab);
    const char *title = *ca_webview_title(tab->view) || !tab->title
        ? ca_webview_title(tab->view) : tab->title;

    set_menu_open(browser, false);
    if (browser->library.panel)
        close_library(browser);
    ca_window_clear_focus(browser->window);
    browser->address_edited = false;
    browser->loading = tab->loading;
    ca_set_text(browser->address, tab->start ? "" : url);
    if (browser->start_search)
        ca_set_text(browser->start_search, "");
    ca_window_set_title(browser->window, *title ? title : BROWSER_NAME);
    if (browser->back) ca_set_disabled(browser->back, !ca_webview_can_go_back(tab->view));
    if (browser->forward) ca_set_disabled(browser->forward, !ca_webview_can_go_forward(tab->view));
    show_status(browser, tab->error ? tab->error : "");
    show_start(browser, tab->start);
    update_page_commands(browser, url);
    set_zoom(browser, tab->zoom);
    if (tab->start)
        focus_address(browser);
}

/** Routes browser shortcuts intercepted by the native window. */
static bool on_overlay_action(BrowserPageOverlayAction action, void *data)
{
    BrowserWindow *browser = data;
    switch (action) {
    case BROWSER_OVERLAY_FOCUS:
        set_menu_open(browser, false);
        focus_address(browser);
        break;
    case BROWSER_OVERLAY_BACK:
        on_back(NULL, browser);
        break;
    case BROWSER_OVERLAY_FORWARD:
        on_forward(NULL, browser);
        break;
    case BROWSER_OVERLAY_RELOAD:
        if (current_page(browser) && !browser->showing_start)
            browser_tab_reload(browser->tabs.active);
        break;
    case BROWSER_OVERLAY_ESCAPE:
        if (browser->menu_open) {
            set_menu_open(browser, false);
        } else if (ca_input_is_focused(browser->address)) {
            const char *url = browser->showing_start ? "" : ca_webview_url(current_page(browser));
            ca_set_text(browser->address, url);
            browser->address_edited = false;
            update_address_action(browser);
            ca_window_clear_focus(browser->window);
        } else if (browser->library.open) {
            close_library(browser);
        } else if (browser->tabs.full_width) {
            browser_tabs_reveal_page(&browser->tabs);
        } else {
            return false;
        }
        break;
    case BROWSER_OVERLAY_BOOKMARK:
        toggle_bookmark(browser);
        break;
    case BROWSER_OVERLAY_HISTORY:
        set_menu_open(browser, false);
        open_library(browser, true);
        break;
    case BROWSER_OVERLAY_NEW_TAB:
        browser_tabs_new(&browser->tabs);
        break;
    case BROWSER_OVERLAY_CLOSE_TAB:
        browser_tabs_close_active(&browser->tabs);
        break;
    }
    ca_instance_wake();
    return true;
}

/** Queues the palette associated with a menu selection. */
static void on_theme_choice(Ca_Button *button, void *data)
{
    BrowserWindow *browser = data;
    for (BrowserTheme theme = 0; theme < BROWSER_THEME_COUNT; ++theme) {
        if (button == browser->theme_choices[theme]) {
            browser->requested_theme = theme;
            return;
        }
    }
}

/** Adds a Causality button and attaches an optional tooltip. */
static Ca_Button *build_button(BrowserWindow *browser, const char *text, const char *style,
                               const char *hint, Ca_ClickFn on_click, bool disabled)
{
    Ca_Button *button = ca_btn_begin(&(Ca_BtnDesc){
        .text = text,
        .style = style,
        .disabled = disabled,
        .on_click = on_click,
        .click_data = browser,
    });
    ca_btn_end();
    if (button && hint)
        ca_tooltip_for_widget(button, &(Ca_TooltipDesc){.text = hint});
    return button;
}

/** Builds the centered address field and compact navigation and menu controls. */
static void build_toolbar(BrowserWindow *browser, const char *initial_url, bool supported)
{
    ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "dock-lane", .no_hover = browser->page_overlap,
    });
    browser->dock_panel = ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "toolbar"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "toolbar-wing"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "history-controls"});
    browser->back = build_button(browser, CA_ICON_NF_COD_CHEVRON_LEFT, "icon-button", "Go back", on_back, true);
    browser->forward = build_button(browser, CA_ICON_NF_COD_CHEVRON_RIGHT, "icon-button", "Go forward", on_forward, true);
    ca_div_end();
    ca_div_end();

    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "address-shell"});
    ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_SEARCH, .style = "address-symbol"});
    browser->address = ca_input(&(Ca_InputDesc){
        .text = initial_url,
        .placeholder = SEARCH_PLACEHOLDER,
        .style = "address",
        .on_change = on_address_edit,
        .change_data = browser,
        .disabled = !supported,
        .select_on_focus = true,
    });
    ca_context_menu(&(Ca_CtxMenuDesc){
        .items = address_menu,
        .item_count = (int)(sizeof(address_menu) / sizeof(address_menu[0])),
        .on_select = on_address_menu,
        .select_data = browser,
        .on_open = on_address_menu_open,
        .open_data = browser,
    });
    browser->address_action = build_button(browser, CA_ICON_NF_COD_REFRESH, "icon-button",
                                           NULL, on_address_action, !supported);
    if (browser->address_action) {
        browser->address_tooltip = ca_tooltip_for_widget(browser->address_action,
                                                       &(Ca_TooltipDesc){.text = "Reload page"});
    }
    ca_div_end();

    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "toolbar-wing toolbar-tail"});
    browser->menu_toggle = build_button(browser, CA_ICON_NF_COD_ELLIPSIS, "icon-button menu-toggle",
                                        "Browser menu", on_menu_toggle, false);
    ca_div_end();
    ca_div_end();
    ca_div_end();
}

/** Builds the native Start Page and its search entry. */
static void build_start_page(BrowserWindow *browser)
{
    browser->start = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "start", .hidden = !browser->showing_start,
    });
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "start-row"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "start-card"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "start-mark"});
    ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_COMPASS, .style = "start-icon"});
    ca_div_end();
    ca_h1(&(Ca_TextDesc){.text = "Causality", .style = "start-title"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "start-search"});
    ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_SEARCH, .style = "address-symbol"});
    browser->start_search = ca_input(&(Ca_InputDesc){
        .placeholder = SEARCH_PLACEHOLDER, .style = "address", .select_on_focus = true,
    });
    build_button(browser, CA_ICON_NF_COD_ARROW_RIGHT, "icon-button search-go", "Go", on_start_search, false);
    ca_div_end();
    ca_div_end();
    ca_div_end();
    ca_div_end();
}

/** Builds the browser command menu beside the browsing area. */
static void build_menu(BrowserWindow *browser, bool supported)
{
    browser->menu = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "app-menu", .hidden = true});
    if (supported) {
        ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "menu-group"});
        ca_text(&(Ca_TextDesc){.text = "Page", .style = "menu-heading"});
        build_button(browser, CA_ICON_NF_COD_HOME "   Start Page", "menu-item", NULL, on_home, false);
        browser->copy_address = build_button(browser, CA_ICON_NF_COD_LINK "   Copy page address",
                                              "menu-item", NULL, on_copy_address, true);
#ifdef __APPLE__
        browser->reset_permissions = build_button(browser,
            CA_ICON_NF_COD_SHIELD "   Reset site permissions", "menu-item",
            "Ask sites to request camera, microphone and notification access again", on_reset_permissions, false);
#endif
        ca_div_end();

        ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "menu-group"});
        ca_text(&(Ca_TextDesc){.text = "Library", .style = "menu-heading"});
        browser->bookmark = build_button(browser, CA_ICON_NF_COD_STAR_EMPTY "   Bookmark this page",
                                         "menu-item", NULL, on_bookmark, true);
        build_button(browser, CA_ICON_NF_COD_BOOKMARK "   Bookmarks", "menu-item", NULL,
                     on_show_bookmarks, false);
        build_button(browser, CA_ICON_NF_COD_HISTORY "   History", "menu-item", NULL,
                     on_show_history, false);
        if (browser_credentials_supported())
            browser->forget_passwords = build_button(browser,
                CA_ICON_NF_COD_KEY "   Forget saved passwords", "menu-item", NULL,
                on_forget_passwords, false);
        ca_div_end();

        ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "menu-group"});
        ca_text(&(Ca_TextDesc){.text = "Page zoom", .style = "menu-heading"});
        ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "menu-segment"});
        browser->zoom_out = build_button(browser, CA_ICON_NF_COD_REMOVE, "icon-button", "Zoom out", on_zoom, false);
        browser->zoom_value = build_button(browser, "100%", "icon-button zoom-value", "Reset zoom", on_zoom, false);
        browser->zoom_in = build_button(browser, CA_ICON_NF_COD_ADD, "icon-button", "Zoom in", on_zoom, false);
        ca_div_end();
        ca_div_end();
    }

    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "menu-group"});
    ca_text(&(Ca_TextDesc){.text = "Appearance", .style = "menu-heading"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "menu-segment"});
    for (BrowserTheme theme = 0; theme < BROWSER_THEME_COUNT; ++theme) {
        browser->theme_choices[theme] = build_button(browser, browser_theme_name(theme),
                                                    theme_choice_style(theme, browser->theme),
                                                    NULL, on_theme_choice, false);
    }
    ca_div_end();
    ca_div_end();
    ca_div_end();
}

/** Creates the rail, shared chrome, and initial browsing surface. */
static void build_window(BrowserWindow *browser, const char *initial_url)
{
    bool supported = ca_webview_supported();
    browser->tabs = (BrowserTabs){
        .window = browser->window,
        .supported = supported,
        .on_select = on_tab_select,
        .on_page_added = on_page_added,
        .on_event = on_page_event,
        .on_error = on_tab_error,
        .allow_navigation = allow_navigation,
        .data = browser,
        .application_name = browser_web_application_name(BROWSER_VERSION,
            browser->application_name, sizeof(browser->application_name))
            ? browser->application_name : NULL,
        .isolated_script = browser_passwords_script(),
    };
    browser->library = (BrowserLibrary){
        .places = &browser->places,
        .on_open = on_library_open,
        .on_close = on_library_close,
        .data = browser,
    };
    browser->passwords = (BrowserPasswords){.on_error = on_tab_error, .data = browser};
    browser->showing_start = !initial_url;
    browser->page_overlap = browser_page_overlay_floats_dock(browser->overlay);
    ca_ui_begin(browser->window, &(Ca_DivDesc){
        .direction = CA_HORIZONTAL,
        .style = browser->page_overlap ? "browser page-overlap" : "browser",
    });
    browser_tabs_build_rail(&browser->tabs);
    browser->content = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "browser-content"});
    Ca_Div *workspace = ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "workspace"});
    ca_div_end();
    browser_passwords_build(&browser->passwords);
    browser->status = ca_text(&(Ca_TextDesc){.style = "status", .hidden = true, .wrap = true});
    build_toolbar(browser, initial_url, supported);

    ca_reconcile_begin(workspace);
    browser->main = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "workspace-main"});
    browser->page_surface = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "page-surface", .clip_content = true,
    });
    if (supported && browser->address)
        build_start_page(browser);
    browser->tabs.supported = supported && browser->address != NULL;
    browser_tabs_build_pages(&browser->tabs, &browser->restored, initial_url);

    if (!current_page(browser)) {
        if (browser->address) ca_set_disabled(browser->address, true);
        if (browser->address_action) ca_set_disabled(browser->address_action, true);
        if (browser->start) ca_set_hidden(browser->start, true);
        ca_set_hidden(browser->tabs.pages, true);
        ca_div_begin(&(Ca_DivDesc){.style = "unavailable"});
        ca_text(&(Ca_TextDesc){
            .text = supported ? "The native WebView could not start." : webview_unavailable,
            .style = "menu-heading",
            .wrap = true,
        });
        ca_div_end();
    }
    ca_div_end();
    browser_library_build(&browser->library);
    ca_div_end();
    build_menu(browser, current_page(browser) != NULL);
    ca_div_end();
    ca_div_end();
    ca_ui_end();

    if (current_page(browser)) {
        update_page_commands(browser, browser_tab_url(browser->tabs.active));
        set_zoom(browser, browser->tabs.active->zoom);
    }
    update_address_action(browser);
    ca_window_set_on_frame(browser->window, on_frame, browser);
}

/** Detaches AppKit views before Causality tears down their window. */
static void on_window_close(Ca_Window *window, void *data)
{
    (void)window;
    BrowserWindow *browser = data;
    browser_notifications_stop();
    ca_window_get_rect(browser->window, &browser->rect[0], &browser->rect[1],
                       &browser->rect[2], &browser->rect[3]);
    save_session(browser, false);
    browser_tabs_cancel_requests(&browser->tabs);
    browser_page_overlay_destroy(browser->overlay);
    browser->overlay = NULL;
}

int browser_run(const char *initial_address)
{
    char initial_url[CA_INPUT_TEXT_MAX];
    if (initial_address &&
        !browser_address_resolve(initial_address, initial_url, sizeof(initial_url))) {
        fputs("Enter a valid HTTP or HTTPS address.\n", stderr);
        return EXIT_FAILURE;
    }

#ifdef __APPLE__
    glfwInitVulkanLoader(vkGetInstanceProcAddr);
#endif

    Ca_Instance *instance = browser_create_ui_instance(BROWSER_NAME);
    if (!instance) {
        fputs("Could not initialize Causality. A Vulkan 1.3-capable graphics device is required.\n", stderr);
        return EXIT_FAILURE;
    }

    BrowserTheme theme = browser_theme_load();
    uint32_t canvas;
    Ca_Stylesheet *stylesheet = browser_theme_create(theme, &canvas);
    if (!stylesheet) {
        ca_instance_destroy(instance);
        fputs("Could not initialize the browser stylesheet.\n", stderr);
        return EXIT_FAILURE;
    }
    ca_instance_set_stylesheet(instance, stylesheet);

    BrowserWindow browser = {
        .stylesheet = stylesheet,
        .theme = theme,
        .requested_theme = theme,
        .zoom = BROWSER_DEFAULT_ZOOM,
    };
    browser_places_load(&browser.places);
    if (!browser_session_load(&browser.restored))
        browser_session_free(&browser.restored);
    if (browser_data_path(SESSION_COOKIE_FILE, browser.cookie_path, sizeof(browser.cookie_path)))
        browser_session_cookies_restore(browser.cookie_path);
    else
        browser.cookie_path[0] = '\0';
    const BrowserSession *saved = &browser.restored;
    bool sized = saved->has_window && saved->width >= WINDOW_MIN_WIDTH &&
                 saved->height >= WINDOW_MIN_HEIGHT;
    browser.window = browser_page_overlay_create_window(instance, &(Ca_WindowDesc){
        .title = BROWSER_NAME,
        .width = sized ? saved->width : 1200,
        .height = sized ? saved->height : 800,
        .native_frame = false,
        .on_close = on_window_close,
        .on_close_data = &browser,
    }, &browser.overlay, on_overlay_action, &browser);
    int result = EXIT_FAILURE;
    if (browser.window) {
        if (!browser_page_overlay_install(browser.overlay)) {
            browser_page_overlay_destroy(browser.overlay);
            browser.overlay = NULL;
        }
        ca_window_set_canvas_color(browser.window, canvas);
        if (sized && browser_screen_shows(saved->x, saved->y, saved->width))
            ca_window_set_position(browser.window, saved->x, saved->y);
        browser_notifications_start(on_notification_activated, on_tab_error, &browser);
        build_window(&browser, initial_address ? initial_url : NULL);
        ca_event_set_handler(instance, CA_EVENT_KEY, on_key, &browser);
        while (ca_instance_tick(instance)) {}
        if (*browser.cookie_path)
            browser_session_cookies_save(browser.cookie_path, true);
        result = EXIT_SUCCESS;
    } else {
        fputs("Could not create the browser window.\n", stderr);
    }
    ca_instance_destroy(instance);
    browser_tabs_destroy(&browser.tabs);
    browser_library_destroy(&browser.library);
    browser_passwords_destroy(&browser.passwords);
    browser_places_free(&browser.places);
    browser_session_free(&browser.restored);
    ca_css_destroy(browser.stylesheet);
    return result;
}
