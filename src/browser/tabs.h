#pragma once

#include "session.h"

#include <ca_webview.h>
#include <causality_config.h>

typedef struct BrowserTabs BrowserTabs;
typedef struct BrowserTabGroup BrowserTabGroup;
typedef struct BrowserTabRequest BrowserTabRequest;

#define BROWSER_START_URL "about:blank"
enum { BROWSER_DEFAULT_ZOOM = 4 };

/** Owns one tab's native page wrapper and state that survives selection changes. */
typedef struct BrowserTab {
    struct BrowserTab *next;
    BrowserTabs *tabs;
    BrowserTabGroup *group;
    struct BrowserTab *opener;
    Ca_Div *frame;
    Ca_Div *rail_row;
    Ca_WebView *view;
    char key[32];
    char *error;
    char *url;
    char *title;
    unsigned char *state;
    size_t state_size;
    size_t zoom;
    bool start;
    bool loading;
    bool pointer_select;
    bool scripted;
    bool closing;
    bool attention;
    bool unloaded;
    bool requested;
} BrowserTab;

/** Owns a window's tab collection and the retained rail and page containers. */
struct BrowserTabs {
    Ca_Window *window;
    Ca_Div *rail_slot;
    Ca_Div *rail;
    Ca_Div *list;
    Ca_Div *editor;
    Ca_Div *pages;
    Ca_TextInput *group_name;
    Ca_Label *title;
    Ca_Button *groups_button;
    Ca_Button *toggle;
    Ca_Button *add;
    BrowserTab *first;
    BrowserTab *active;
    BrowserTabRequest *requests;
    BrowserTabGroup *groups;
    BrowserTabGroup *remove_group;
    uint64_t next_key;
    bool expanded;
    bool full_width;
    bool picking_group;
    bool list_dirty;
    bool changed;
    bool supported;
    const char *application_name;
    const char *isolated_script;
    void (*on_select)(void *data);
    void (*on_page_added)(void *data);
    void (*on_event)(BrowserTab *tab, const Ca_WebViewEvent *event, void *data);
    void (*on_error)(const char *message, void *data);
    Ca_WebViewNavigateFn allow_navigation;
    void *data;
};

/** Builds the rail into the active Causality container. */
void browser_tabs_build_rail(BrowserTabs *tabs);

/**
 * Builds the page host and, when WebView is supported, restores the saved tabs and groups.
 * Restored pages load when first selected. initial_url opens in its own selected tab and may
 * be NULL; a Start Page is created when there is nothing else to show.
 */
void browser_tabs_build_pages(BrowserTabs *tabs, const BrowserSession *session,
                              const char *initial_url);

/** Returns the tab's last known address, or "" before it has one. */
const char *browser_tab_url(const BrowserTab *tab);

/** Reloads the tab's page, retrying its address when nothing has loaded. */
void browser_tab_reload(BrowserTab *tab);

/** Returns the tab with the given key, or NULL after it closes. */
BrowserTab *browser_tabs_find(const BrowserTabs *tabs, const char *key);

/** Queues selection of a tab. */
void browser_tabs_show(BrowserTab *tab);

/** Records the rail, groups, and restorable tabs into an empty session. */
bool browser_tabs_snapshot(const BrowserTabs *tabs, BrowserSession *session);

/** Applies queued operations and updates the active build context. */
void browser_tabs_tick(BrowserTabs *tabs);

/** Updates visibility and the Start Page state of the active tab. */
void browser_tabs_show_start(BrowserTabs *tabs, bool start);

/** Collapses the rail if it currently takes up the entire workspace. */
void browser_tabs_reveal_page(BrowserTabs *tabs);

/** Queues an ungrouped blank tab. */
void browser_tabs_new(BrowserTabs *tabs);

/** Queues removal of the active tab. */
void browser_tabs_close_active(BrowserTabs *tabs);

/** Drops queued tabs, closing their unshown pages. Call while the window still exists. */
void browser_tabs_cancel_requests(BrowserTabs *tabs);

/** Frees model state after the owning Causality instance has been destroyed. */
void browser_tabs_destroy(BrowserTabs *tabs);
