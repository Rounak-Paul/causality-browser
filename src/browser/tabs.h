#pragma once

#include "session.h"

#include <ca_webview.h>
#include <causality_config.h>

typedef struct BrowserTabs BrowserTabs;
typedef struct BrowserTabRequest BrowserTabRequest;

#define BROWSER_START_URL "about:blank"
enum { BROWSER_DEFAULT_ZOOM = 4, BROWSER_CLOSED_TABS = 25 };

/** A named set of tabs and whether its list is folded away. */
typedef struct BrowserTabGroup {
    struct BrowserTabGroup *next;
    BrowserTabs *tabs;
    char key[32];
    char name[BROWSER_GROUP_NAME_MAX + 1];
    bool collapsed;
    bool removing;
} BrowserTabGroup;

/** Owns one tab's native page wrapper and state that survives selection changes. */
typedef struct BrowserTab {
    struct BrowserTab *next;
    BrowserTabs *tabs;
    BrowserTabGroup *group;
    struct BrowserTab *opener;
    Ca_Div *frame;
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
    bool scripted;
    bool closing;
    bool attention;
    bool unloaded;
    bool requested;
} BrowserTab;

/**
 * Owns a window's tabs and groups and their native pages. list_dirty marks a change a view of
 * the tabs must reflect; changed marks one the saved session must.
 */
struct BrowserTabs {
    Ca_Div *pages;
    BrowserTab *first;
    BrowserTab *active;
    BrowserTabRequest *requests;
    BrowserTabGroup *groups;
    char *closed[BROWSER_CLOSED_TABS];
    size_t closed_count;
    uint64_t next_key;
    bool list_dirty;
    bool changed;
    bool supported;
    const char *application_name;
    const char *isolated_script;
    void (*on_select)(void *data);
    void (*on_event)(BrowserTab *tab, const Ca_WebViewEvent *event, void *data);
    void (*on_error)(const char *message, void *data);
    Ca_WebViewNavigateFn allow_navigation;
    void *data;
};

/** Builds the page host into the active container. */
void browser_tabs_build_pages(BrowserTabs *tabs);

/**
 * When WebView is supported, restores the saved tabs and groups. Restored pages load when
 * first selected. initial_url opens in its own selected tab and may be NULL; a Start Page is
 * created when there is nothing else to show. Call inside the window's UI build context once
 * every view of the tabs is built.
 */
void browser_tabs_open_session(BrowserTabs *tabs, const BrowserSession *session,
                               const char *initial_url);

/** Applies queued openings, selections and removals. Call once per frame. */
void browser_tabs_tick(BrowserTabs *tabs);

/** Updates visibility and the Start Page state of the active tab. */
void browser_tabs_show_start(BrowserTabs *tabs, bool start);

/** Queues an ungrouped blank tab. */
void browser_tabs_new(BrowserTabs *tabs);

/** Queues a blank tab inside a group. */
void browser_tabs_new_in_group(BrowserTabGroup *group);

/** Queues a copy of a tab's address beside it. */
void browser_tabs_duplicate(BrowserTab *tab);

/** Reports whether a closed page can be reopened. */
bool browser_tabs_can_reopen(const BrowserTabs *tabs);

/** Reopens the most recently closed page. Returns false when there is none. */
bool browser_tabs_reopen(BrowserTabs *tabs);

/** Queues removal of a tab; the last tab is replaced by a Start Page. */
void browser_tabs_close(BrowserTab *tab);

/** Selects a tab and queues removal of every other one. */
void browser_tabs_close_others(BrowserTab *keep);

/** Queues removal of a group and its tabs. */
void browser_tabs_close_group(BrowserTabGroup *group);

/** Writes tabs in display order, ungrouped first, and returns how many were written. */
size_t browser_tabs_ordered(const BrowserTabs *tabs, BrowserTab **order, size_t capacity);

/** Selects the tab one display position forward or back, wrapping around. */
void browser_tabs_step(BrowserTabs *tabs, int direction);

/** Selects the tab at a display position; an out-of-range index selects the last. */
void browser_tabs_show_index(BrowserTabs *tabs, long index);

/** Queues selection of a tab. */
void browser_tabs_show(BrowserTab *tab);

/** Creates a numbered group, moving first_member into it when not NULL. */
BrowserTabGroup *browser_tabs_create_group(BrowserTabs *tabs, BrowserTab *first_member);

/** Moves a tab into a group, or out of any group when NULL. */
void browser_tabs_move(BrowserTab *tab, BrowserTabGroup *group);

/** Renames a group; blank or overlong names are ignored. */
void browser_tabs_rename_group(BrowserTabGroup *group, const char *name);

/** Folds or unfolds a group. */
void browser_tabs_toggle_group(BrowserTabGroup *group);

/** Queues removal of a group, keeping its tabs. */
void browser_tabs_ungroup(BrowserTabGroup *group);

/** Returns the tab's last known address, or "" before it has one. */
const char *browser_tab_url(const BrowserTab *tab);

/** Returns the page title, falling back to its address or a name for a new tab. */
const char *browser_tab_title(const BrowserTab *tab);

/** Reloads the tab's page, retrying its address when nothing has loaded. */
void browser_tab_reload(BrowserTab *tab);

/** Returns the tab with the given key, or NULL after it closes. */
BrowserTab *browser_tabs_find(const BrowserTabs *tabs, const char *key);

/** Records the groups and restorable tabs into an empty session. */
bool browser_tabs_snapshot(const BrowserTabs *tabs, BrowserSession *session);

/** Drops queued tabs, closing their unshown pages. Call while the window still exists. */
void browser_tabs_cancel_requests(BrowserTabs *tabs);

/** Frees model state after the owning Causality instance has been destroyed. */
void browser_tabs_destroy(BrowserTabs *tabs);
