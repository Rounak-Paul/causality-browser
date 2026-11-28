#include "window.h"
#include "address.h"
#include "commands.h"
#include "favicons.h"
#include "passwords.h"
#include "places.h"
#include "session.h"
#include "tabs.h"
#include "../appearance/theme.h"
#include "../system/data_path.h"
#include "../system/external_url.h"
#include "../system/notifications.h"
#include "../system/shortcuts.h"
#include "../system/web_platform.h"
#include "../ui/library.h"
#include "../ui/menu.h"
#include "../ui/notices.h"
#include "../ui/sidebar.h"
#include "../ui/start_page.h"
#include "../ui/toolbar.h"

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
#define SESSION_COOKIE_FILE "session-cookies"

#if defined(_WIN32)
static const char webview_unavailable[] =
    "A WebView2-enabled build and the Microsoft Edge WebView2 Runtime are required.";
#elif defined(__linux__)
static const char webview_unavailable[] =
    "A WebKitGTK-enabled build and an X11 or XWayland session are required.";
#else
static const char webview_unavailable[] = "The native WebView is unavailable.";
#endif

/* Changes are written together after this pause, so busy pages cost one write per interval. */
static const double session_save_delay = 2.0;

enum {
    WINDOW_MIN_WIDTH = 480,
    WINDOW_MIN_HEIGHT = 360,
    /* Below this width the tab rail shows icons only. */
    NARROW_WIDTH = 720,
};

static const int zoom_levels[] = {50, 67, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
enum { ZOOM_LEVELS = (int)(sizeof(zoom_levels) / sizeof(zoom_levels[0])) };

/** Owns one window: the tab model, the views over it, and saved browsing data. */
typedef struct BrowserWindow {
    Ca_Window *window;
    BrowserShortcuts *shortcuts;
    Ca_Stylesheet *stylesheet;
    Ca_Div *surface;
    BrowserTabs tabs;
    BrowserSidebar sidebar;
    BrowserToolbar toolbar;
    BrowserMenu menu;
    BrowserNotices notices;
    BrowserStartPage start;
    BrowserLibrary library;
    BrowserPasswords passwords;
    BrowserPlaces places;
    BrowserFavicons favicons;
    BrowserSession restored;
    char application_name[128];
    char cookie_path[4096];
    double save_deadline;
    int rect[4];
    float pointer_x, pointer_y;
    unsigned places_revision;
    BrowserTheme theme;
    BrowserTheme requested_theme;
} BrowserWindow;

/** Returns the wall clock in seconds. */
static double now_seconds(void)
{
    struct timespec now;
    return timespec_get(&now, TIME_UTC) ? (double)now.tv_sec + (double)now.tv_nsec * 1e-9 : 0.0;
}

/** Reports whether an address is an ordinary web page. */
static bool web_address(const char *url)
{
    return strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0;
}

/** Tests a main-frame address before navigation or reopening it. */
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

/** Returns the active tab's address when it is a page that can be remembered. */
static const char *page_address(const BrowserWindow *browser)
{
    const BrowserTab *tab = browser->tabs.active;
    const char *url = tab && !tab->start ? browser_tab_url(tab) : "";
    return web_address(url) ? url : "";
}

/** Shows the library, the Start Page or the web page in the space below the toolbar. */
static void update_surface(BrowserWindow *browser)
{
    const BrowserTab *tab = browser->tabs.active;
    bool library = browser->library.open;
    bool start = !library && tab && tab->start;
    browser_start_page_show(&browser->start, start);
    if (browser->surface)
        ca_set_hidden(browser->surface, library || start);
}

/** Reflects the active page's bookmark state in the toolbar. */
static void update_bookmark(BrowserWindow *browser)
{
    const char *url = page_address(browser);
    browser->places_revision = browser->places.revision;
    browser_toolbar_set_bookmark(&browser->toolbar, *url != '\0',
        *url && browser_places_bookmarked(&browser->places, url));
}

/** Shows or closes the browser menu. */
static void set_menu_open(BrowserWindow *browser, bool open)
{
    if (!browser->menu.panel || browser->menu.open == open)
        return;
    if (open) {
        const char *url = page_address(browser);
        browser_menu_open(&browser->menu, &(BrowserMenuState){
            .bookmarkable = *url != '\0',
            .bookmarked = *url && browser_places_bookmarked(&browser->places, url),
            .copyable = *url != '\0',
            .reopenable = browser_tabs_can_reopen(&browser->tabs),
        });
    } else {
        browser_menu_close(&browser->menu);
    }
    browser_toolbar_set_menu_open(&browser->toolbar, open);
}

/** Returns from the library to the active tab. */
static void close_library(BrowserWindow *browser)
{
    browser_library_hide(&browser->library);
    update_surface(browser);
}

/** Replaces the page with the history or bookmarks. */
static void open_library(BrowserWindow *browser, bool history)
{
    if (!browser->library.panel || !browser->tabs.active)
        return;
    ca_webview_blur(current_page(browser));
    ca_window_clear_focus(browser->window);
    browser_library_show(&browser->library, history);
    update_surface(browser);
}

/** Focuses the address field. */
static void focus_address(BrowserWindow *browser)
{
    if (!current_page(browser))
        return;
    ca_webview_blur(current_page(browser));
    browser_toolbar_focus(&browser->toolbar);
}

/** Applies a zoom level to the active page. */
static void set_zoom(BrowserWindow *browser, long level)
{
    BrowserTab *tab = browser->tabs.active;
    if (!tab)
        return;
    if (level < 0)
        level = 0;
    if (level >= ZOOM_LEVELS)
        level = ZOOM_LEVELS - 1;
    if (tab->zoom != (size_t)level) {
        tab->zoom = (size_t)level;
        browser->tabs.changed = true;
    }
    ca_webview_set_zoom(tab->view, zoom_levels[level] / 100.0);
    browser_menu_set_zoom(&browser->menu, zoom_levels[level], level > 0, level < ZOOM_LEVELS - 1);
}

/** Steps the zoom from the keyboard or menu, announcing it when the menu is closed. */
static void change_zoom(BrowserWindow *browser, long level)
{
    set_zoom(browser, level);
    if (!browser->menu.open && browser->tabs.active) {
        char message[32];
        snprintf(message, sizeof(message), "Zoom %d%%", zoom_levels[browser->tabs.active->zoom]);
        browser_notices_show(&browser->notices, message);
    }
}

/** Opens the address or search query in the active tab. */
static void submit_address(const char *text, void *data)
{
    BrowserWindow *browser = data;
    if (!current_page(browser) || !*text)
        return;

    char url[CA_INPUT_TEXT_MAX];
    if (!browser_address_or_search(text, url, sizeof(url)) ||
        !ca_webview_load_url(current_page(browser), url)) {
        browser_notices_show(&browser->notices, "Enter a web address or a shorter search query.");
        return;
    }

    set_menu_open(browser, false);
    browser_library_hide(&browser->library);
    ca_window_clear_focus(browser->window);
    browser_tabs_show_start(&browser->tabs, false);
    browser_toolbar_set_page(&browser->toolbar, url);
    update_surface(browser);
    ca_webview_focus(current_page(browser));
}

/** Adds or removes a bookmark for the active page. */
static void toggle_bookmark(BrowserWindow *browser)
{
    const char *url = page_address(browser);
    if (!*url)
        return;
    const char *title = browser->tabs.active->title ? browser->tabs.active->title : "";
    bool added = !browser_places_bookmarked(&browser->places, url);
    if (!browser_places_toggle_bookmark(&browser->places, url, title))
        browser_notices_show(&browser->notices, "The bookmark could not be added.");
    else
        browser_notices_show(&browser->notices, added ? "Bookmark added" : "Bookmark removed");
    update_bookmark(browser);
}

/** Closes the innermost thing Escape applies to. Returns false so the page can have the key. */
static bool escape(BrowserWindow *browser)
{
    if (browser->menu.open) {
        set_menu_open(browser, false);
        return true;
    }
    if (browser_toolbar_escape(&browser->toolbar))
        return true;
    if (browser->library.open) {
        close_library(browser);
        return true;
    }
    if (browser->tabs.active && browser->tabs.active->loading &&
        !ca_webview_has_focus(current_page(browser))) {
        ca_webview_stop(current_page(browser));
        return true;
    }
    return false;
}

/** Runs a command from the toolbar, sidebar, menu or keyboard. */
static bool on_command(BrowserCommand command, void *data)
{
    BrowserWindow *browser = data;
    BrowserTab *tab = browser->tabs.active;
    if (!tab || command == BROWSER_COMMAND_NONE)
        return false;
    if (command == BROWSER_COMMAND_ESCAPE) {
        bool handled = escape(browser);
        ca_instance_wake();
        return handled;
    }

    bool keeps_menu = command == BROWSER_COMMAND_TOGGLE_MENU ||
        (command >= BROWSER_COMMAND_ZOOM_IN && command <= BROWSER_COMMAND_ZOOM_RESET) ||
        command == BROWSER_COMMAND_RESET_PERMISSIONS ||
        command == BROWSER_COMMAND_FORGET_PASSWORDS;
    if (!keeps_menu)
        set_menu_open(browser, false);

    if (command >= BROWSER_COMMAND_TAB_FIRST && command <= BROWSER_COMMAND_TAB_LAST) {
        browser_tabs_show_index(&browser->tabs, command == BROWSER_COMMAND_TAB_LAST
                                ? -1 : command - BROWSER_COMMAND_TAB_FIRST);
        ca_instance_wake();
        return true;
    }

    switch (command) {
    case BROWSER_COMMAND_NEW_TAB: browser_tabs_new(&browser->tabs); break;
    case BROWSER_COMMAND_CLOSE_TAB: browser_tabs_close(tab); break;
    case BROWSER_COMMAND_REOPEN_TAB: browser_tabs_reopen(&browser->tabs); break;
    case BROWSER_COMMAND_NEXT_TAB: browser_tabs_step(&browser->tabs, 1); break;
    case BROWSER_COMMAND_PREVIOUS_TAB: browser_tabs_step(&browser->tabs, -1); break;
    case BROWSER_COMMAND_FOCUS_ADDRESS: focus_address(browser); break;
    case BROWSER_COMMAND_RELOAD:
        if (!tab->start) {
            close_library(browser);
            browser_tab_reload(tab);
        }
        break;
    case BROWSER_COMMAND_STOP:
        ca_webview_stop(tab->view);
        tab->loading = false;
        browser_toolbar_set_loading(&browser->toolbar, false, 0.0);
        browser->tabs.list_dirty = true;
        break;
    case BROWSER_COMMAND_BACK:
        close_library(browser);
        ca_webview_go_back(tab->view);
        break;
    case BROWSER_COMMAND_FORWARD:
        close_library(browser);
        ca_webview_go_forward(tab->view);
        break;
    case BROWSER_COMMAND_HOME:
        close_library(browser);
        if (!tab->start && !ca_webview_load_url(tab->view, BROWSER_START_URL))
            browser_notices_show(&browser->notices, "The Start Page could not open.");
        break;
    case BROWSER_COMMAND_BOOKMARK: toggle_bookmark(browser); break;
    case BROWSER_COMMAND_BOOKMARKS: open_library(browser, false); break;
    case BROWSER_COMMAND_HISTORY: open_library(browser, true); break;
    case BROWSER_COMMAND_ZOOM_IN: change_zoom(browser, (long)tab->zoom + 1); break;
    case BROWSER_COMMAND_ZOOM_OUT: change_zoom(browser, (long)tab->zoom - 1); break;
    case BROWSER_COMMAND_ZOOM_RESET: change_zoom(browser, BROWSER_DEFAULT_ZOOM); break;
    case BROWSER_COMMAND_TOGGLE_SIDEBAR: browser_sidebar_toggle(&browser->sidebar); break;
    case BROWSER_COMMAND_TOGGLE_MENU: set_menu_open(browser, !browser->menu.open); break;
    case BROWSER_COMMAND_COPY_ADDRESS:
        if (*page_address(browser)) {
            ca_clipboard_set_text(browser->window, page_address(browser));
            browser_notices_show(&browser->notices, "Address copied");
        }
        break;
    case BROWSER_COMMAND_RESET_PERMISSIONS:
        ca_webview_forget_permissions();
        browser_menu_report(&browser->menu, command, "Permissions reset");
        break;
    case BROWSER_COMMAND_FORGET_PASSWORDS:
        browser_menu_report(&browser->menu, command, browser_credentials_clear()
                            ? "Passwords removed" : "Could not remove passwords");
        break;
    default:
        return false;
    }
    ca_instance_wake();
    return true;
}

/** Applies a requested palette to the retained UI and saves the selection. */
static void apply_theme(BrowserWindow *browser)
{
    BrowserTheme theme = browser->requested_theme;
    uint32_t canvas;
    Ca_Stylesheet *stylesheet = browser_theme_create(theme, &canvas);
    if (!stylesheet) {
        browser->requested_theme = browser->theme;
        browser_notices_show(&browser->notices, "Could not change the theme.");
        return;
    }
    ca_instance_set_stylesheet(ca_window_instance(browser->window), stylesheet);
    ca_window_set_canvas_color(browser->window, canvas);
    ca_css_destroy(browser->stylesheet);
    browser->stylesheet = stylesheet;
    browser->theme = theme;
    browser_menu_set_theme(&browser->menu, theme);
    if (!browser_theme_save(theme))
        fputs("Could not save the browser theme preference.\n", stderr);
}

/** Queues the palette chosen in the menu. */
static void on_theme(BrowserTheme theme, void *data)
{
    BrowserWindow *browser = data;
    browser->requested_theme = theme;
}

/** Shows a download's progress using the saved file's name. */
static void show_download(BrowserWindow *browser, const char *action, const char *path)
{
    const char *name = strrchr(path, '/');
    char message[512];
    snprintf(message, sizeof(message), "%s %s", action, name ? name + 1 : path);
    browser_notices_show(&browser->notices, message);
}

/** Records visits and page titles in the history. */
static void record_history(BrowserWindow *browser, const Ca_WebViewEvent *event)
{
    if (!web_address(event->url))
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

/** Projects native page events into the chrome without rebuilding the page. */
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
        browser_notices_show(&browser->notices,
                             *event->detail ? event->detail : "The download failed.");
        return;
    case CA_WEBVIEW_EVENT_EXTERNAL_URL:
        if (!browser_external_url_open(event->detail))
            browser_notices_show(&browser->notices, "This link cannot be opened.");
        return;
    case CA_WEBVIEW_EVENT_LOAD_STARTED:
    case CA_WEBVIEW_EVENT_LOAD_FINISHED:
        /* The tab list shows which tabs are loading. */
        browser->tabs.list_dirty = true;
        if (event->type == CA_WEBVIEW_EVENT_LOAD_FINISHED)
            browser_favicons_request(&browser->favicons, tab->view, event->url);
        break;
    default:
        break;
    }

    if (tab != browser->tabs.active)
        return;
    browser_toolbar_set_loading(&browser->toolbar, event->loading, event->progress);

    switch (event->type) {
    case CA_WEBVIEW_EVENT_URL_CHANGED:
        if (*event->url) {
            browser_tabs_show_start(&browser->tabs, tab->start);
            browser_toolbar_set_page(&browser->toolbar, tab->start ? "" : event->url);
            update_surface(browser);
        }
        update_bookmark(browser);
        break;
    case CA_WEBVIEW_EVENT_TITLE_CHANGED:
        ca_window_set_title(browser->window, *event->title ? event->title : BROWSER_NAME);
        break;
    case CA_WEBVIEW_EVENT_HISTORY_CHANGED:
        browser_toolbar_set_history(&browser->toolbar, event->can_go_back, event->can_go_forward);
        break;
    case CA_WEBVIEW_EVENT_LOAD_FAILED:
        browser_notices_show(&browser->notices,
                             *event->detail ? event->detail : "The page could not load.");
        break;
    case CA_WEBVIEW_EVENT_PROCESS_TERMINATED:
        browser_notices_show(&browser->notices, "The page process exited. Reload to try again.");
        break;
    default:
        break;
    }
}

/** Forwards failures from components to the notice area. */
static void on_error(const char *message, void *data)
{
    BrowserWindow *browser = data;
    browser_notices_show(&browser->notices, message);
}

/** Projects the selected tab's retained navigation state into the chrome. */
static void on_tab_select(void *data)
{
    BrowserWindow *browser = data;
    BrowserTab *tab = browser->tabs.active;
    set_menu_open(browser, false);
    browser_library_hide(&browser->library);
    ca_window_clear_focus(browser->window);
    ca_window_set_title(browser->window, browser_tab_title(tab));
    browser_toolbar_set_page(&browser->toolbar, tab->start ? "" : browser_tab_url(tab));
    browser_toolbar_set_history(&browser->toolbar, ca_webview_can_go_back(tab->view),
                                ca_webview_can_go_forward(tab->view));
    browser_toolbar_set_loading(&browser->toolbar, tab->loading,
                                ca_webview_progress(tab->view));
    browser_notices_show(&browser->notices, tab->error ? tab->error : "");
    update_surface(browser);
    update_bookmark(browser);
    set_zoom(browser, (long)tab->zoom);
    if (tab->start)
        focus_address(browser);
}

/** Opens a link from the Start Page or library. */
static void on_open_link(const char *url, void *data)
{
    submit_address(url, data);
}

/** Returns to the page after the library closes itself. */
static void on_library_close(void *data)
{
    close_library(data);
}

/** Tracks the pointer so a press can be tested against floating panels. */
static void on_pointer_move(const Ca_Event *event, void *data)
{
    BrowserWindow *browser = data;
    browser->pointer_x = (float)event->mouse_pos.x;
    browser->pointer_y = (float)event->mouse_pos.y;
}

/** Closes the menu when the user presses anywhere else in the chrome. */
static void on_pointer_button(const Ca_Event *event, void *data)
{
    BrowserWindow *browser = data;
    if (event->mouse_button.action != CA_PRESS || !browser->menu.open ||
        browser_menu_contains(&browser->menu, browser->pointer_x, browser->pointer_y))
        return;
    float x, y, width, height;
    ca_div_screen_rect(browser->toolbar.menu_side, &x, &y, &width, &height);
    if (browser->pointer_x >= x && browser->pointer_x < x + width &&
        browser->pointer_y >= y && browser->pointer_y < y + height)
        return;
    set_menu_open(browser, false);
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
        .expanded = !browser->sidebar.collapsed,
    };
    if (!browser_tabs_snapshot(&browser->tabs, &session) || !browser_session_save(&session))
        fputs("Could not save the browsing session.\n", stderr);
    browser_session_free(&session);
    if (*browser->cookie_path)
        browser_session_cookies_save(browser->cookie_path, wait_for_cookies);
}

/** Saves the session shortly after the window or its tabs change. */
static void schedule_session_save(BrowserWindow *browser, double now)
{
    int rect[4];
    ca_window_get_rect(browser->window, &rect[0], &rect[1], &rect[2], &rect[3]);
    bool moved = memcmp(rect, browser->rect, sizeof(rect)) != 0;
    memcpy(browser->rect, rect, sizeof(rect));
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

/** Applies pending model changes and refreshes each view. */
static void on_frame(void *data)
{
    BrowserWindow *browser = data;
    double now = now_seconds();
    browser_tabs_tick(&browser->tabs);
    if (browser->requested_theme != browser->theme)
        apply_theme(browser);
    if (browser->menu.open && current_page(browser) &&
        ca_webview_has_focus(current_page(browser)))
        set_menu_open(browser, false);
    if (browser->places_revision != browser->places.revision)
        update_bookmark(browser);

    browser_toolbar_tick(&browser->toolbar);
    const BrowserTab *tab = browser->tabs.active;
    browser_start_page_tick(&browser->start, !browser->library.open && tab && tab->start);
    browser_library_tick(&browser->library);
    int width = 0;
    ca_window_get_rect(browser->window, NULL, NULL, &width, NULL);
    browser_sidebar_tick(&browser->sidebar, width < NARROW_WIDTH);
    browser_notices_tick(&browser->notices, now);
    schedule_session_save(browser, now);
}

/** Handles shortcuts that reach the Causality window. */
static void on_key(const Ca_Event *event, void *data)
{
    BrowserWindow *browser = data;
    if (event->window != browser->window || event->key.action != CA_PRESS)
        return;
#ifdef __APPLE__
    const int primary = CA_MOD_SUPER;
#else
    const int primary = CA_MOD_CONTROL;
#endif
    unsigned modifiers = 0;
    if (event->key.mods & primary) modifiers |= BROWSER_MOD_PRIMARY;
    if (event->key.mods & CA_MOD_SHIFT) modifiers |= BROWSER_MOD_SHIFT;
    if (event->key.mods & CA_MOD_ALT) modifiers |= BROWSER_MOD_ALT;
    if (primary != CA_MOD_CONTROL && (event->key.mods & CA_MOD_CONTROL))
        modifiers |= BROWSER_MOD_CONTROL;

    int key = event->key.key;
    if (key == CA_KEY_ESCAPE) key = BROWSER_KEY_ESCAPE;
    else if (key == CA_KEY_TAB) key = BROWSER_KEY_TAB;
    else if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    else if (key > 126) return;
#ifndef __APPLE__
    /* Control is the primary modifier, but tab cycling names it directly. */
    if (key == BROWSER_KEY_TAB && (modifiers & BROWSER_MOD_PRIMARY))
        modifiers = (modifiers & ~BROWSER_MOD_PRIMARY) | BROWSER_MOD_CONTROL;
#endif
    on_command(browser_command_for_key(key, modifiers), browser);
}

/** Creates the sidebar, toolbar, content areas and floating panels. */
static void build_window(BrowserWindow *browser, const char *initial_url)
{
    bool supported = ca_webview_supported();
    /* The island floats over full-height pages where they can show it; elsewhere it has a lane. */
    bool floats = ca_webview_supports_floating();
    browser->tabs = (BrowserTabs){
        .supported = supported,
        .on_select = on_tab_select,
        .on_event = on_page_event,
        .on_error = on_error,
        .allow_navigation = allow_navigation,
        .data = browser,
        .application_name = browser_web_application_name(BROWSER_VERSION,
            browser->application_name, sizeof(browser->application_name))
            ? browser->application_name : NULL,
        .isolated_script = browser_passwords_script(),
    };
    browser->favicons.instance = ca_window_instance(browser->window);
    browser->sidebar = (BrowserSidebar){
        .tabs = &browser->tabs, .favicons = &browser->favicons,
        .collapsed = !browser->restored.expanded,
        .on_command = on_command, .data = browser,
    };
    browser->toolbar = (BrowserToolbar){
        .window = browser->window, .places = &browser->places,
        .on_command = on_command, .on_submit = submit_address, .data = browser,
    };
    browser->menu = (BrowserMenu){.on_command = on_command, .on_theme = on_theme, .data = browser};
    browser->notices = (BrowserNotices){.window = browser->window};
    browser->start = (BrowserStartPage){
        .places = &browser->places, .favicons = &browser->favicons,
        .on_submit = submit_address, .data = browser,
    };
    browser->library = (BrowserLibrary){
        .places = &browser->places, .favicons = &browser->favicons,
        .on_open = on_open_link, .on_close = on_library_close, .data = browser,
    };
    browser->passwords = (BrowserPasswords){.on_error = on_error, .data = browser};

    ca_ui_begin(browser->window, &(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = floats ? "browser floats" : "browser",
    });
    browser_sidebar_build(&browser->sidebar);
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "main"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "body"});
    browser->surface = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "page-surface", .clip_content = true,
    });
    browser_tabs_build_pages(&browser->tabs);
    ca_div_end();
    browser_start_page_build(&browser->start);
    browser_library_build(&browser->library);
    ca_div_end();
    browser_toolbar_build(&browser->toolbar, floats);
    browser_passwords_build(&browser->passwords);
    browser_menu_build(&browser->menu, browser->theme, browser_credentials_supported(),
#ifdef __APPLE__
                       true
#else
                       false
#endif
    );
    browser_notices_build(&browser->notices);
    browser_toolbar_build_suggestions(&browser->toolbar);
    ca_div_end();
    /* Opening tabs builds their pages, which needs the UI context, and selecting one updates
       every view, so they open last but before the tree is closed. */
    browser_tabs_open_session(&browser->tabs, &browser->restored, initial_url);
    ca_ui_end();

    if (!current_page(browser)) {
        ca_set_disabled(browser->toolbar.address, true);
        browser_notices_show(&browser->notices, supported
            ? "The native WebView could not start." : webview_unavailable);
    }
    ca_window_set_on_frame(browser->window, on_frame, browser);
}

/** Saves state and releases platform resources before Causality destroys the window. */
static void on_window_close(Ca_Window *window, void *data)
{
    (void)window;
    BrowserWindow *browser = data;
    browser_notifications_stop();
    ca_window_get_rect(browser->window, &browser->rect[0], &browser->rect[1],
                       &browser->rect[2], &browser->rect[3]);
    save_session(browser, false);
    browser_tabs_cancel_requests(&browser->tabs);
    browser_shortcuts_remove(browser->shortcuts);
    browser->shortcuts = NULL;
    browser_favicons_destroy(&browser->favicons);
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
    BrowserWindow *browser = calloc(1, sizeof(*browser));
    if (!stylesheet || !browser) {
        ca_css_destroy(stylesheet);
        free(browser);
        ca_instance_destroy(instance);
        fputs("Could not initialize the browser window.\n", stderr);
        return EXIT_FAILURE;
    }
    ca_instance_set_stylesheet(instance, stylesheet);
    browser->stylesheet = stylesheet;
    browser->theme = browser->requested_theme = theme;

    browser_places_load(&browser->places);
    if (!browser_session_load(&browser->restored)) {
        browser_session_free(&browser->restored);
    }
    if (browser_data_path(SESSION_COOKIE_FILE, browser->cookie_path, sizeof(browser->cookie_path)))
        browser_session_cookies_restore(browser->cookie_path);
    else
        browser->cookie_path[0] = '\0';
    const BrowserSession *saved = &browser->restored;
    bool sized = saved->has_window && saved->width >= WINDOW_MIN_WIDTH &&
                 saved->height >= WINDOW_MIN_HEIGHT;
    browser->window = ca_window_create(instance, &(Ca_WindowDesc){
        .title = BROWSER_NAME,
        .width = sized ? saved->width : 1200,
        .height = sized ? saved->height : 800,
        .on_close = on_window_close,
        .on_close_data = browser,
    });

    int result = EXIT_FAILURE;
    if (browser->window) {
        ca_window_set_canvas_color(browser->window, canvas);
        if (sized && browser_screen_shows(saved->x, saved->y, saved->width))
            ca_window_set_position(browser->window, saved->x, saved->y);
        browser_notifications_start(on_notification_activated, on_error, browser);
        build_window(browser, initial_address ? initial_url : NULL);
        browser->shortcuts = browser_shortcuts_install(on_command, browser);
        ca_event_set_handler(instance, CA_EVENT_KEY, on_key, browser);
        ca_event_set_handler(instance, CA_EVENT_MOUSE_MOVE, on_pointer_move, browser);
        ca_event_set_handler(instance, CA_EVENT_MOUSE_BUTTON, on_pointer_button, browser);
        while (ca_instance_tick(instance)) {}
        if (*browser->cookie_path)
            browser_session_cookies_save(browser->cookie_path, true);
        result = EXIT_SUCCESS;
    } else {
        fputs("Could not create the browser window.\n", stderr);
    }
    ca_instance_destroy(instance);
    browser_tabs_destroy(&browser->tabs);
    browser_sidebar_destroy(&browser->sidebar);
    browser_toolbar_destroy(&browser->toolbar);
    browser_start_page_destroy(&browser->start);
    browser_library_destroy(&browser->library);
    browser_passwords_destroy(&browser->passwords);
    browser_places_free(&browser->places);
    browser_session_free(&browser->restored);
    ca_css_destroy(browser->stylesheet);
    free(browser);
    return result;
}
