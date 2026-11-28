#pragma once

#include "../browser/commands.h"
#include "../browser/favicons.h"
#include "../browser/tabs.h"

#include <causality.h>

typedef struct BrowserSidebar BrowserSidebar;

/** What one list row stands for; a tab row has no group set. */
typedef struct BrowserSidebarRow {
    BrowserSidebar *sidebar;
    Ca_Div *div;
    BrowserTab *tab;
    BrowserTabGroup *group;
} BrowserSidebarRow;

/** The vertical list of tabs and groups, as titles or as compact icons. */
struct BrowserSidebar {
    BrowserTabs *tabs;
    BrowserFavicons *favicons;
    Ca_Div *panel;
    Ca_Div *list;
    Ca_Button *new_tab;
    Ca_Button *bookmarks;
    Ca_Button *history;
    Ca_Button *toggle;
    Ca_TextInput *name;
    BrowserTabGroup *renaming;
    BrowserTab *pressed;
    /* Rows are allocated individually so widget callbacks can keep pointing at them. */
    BrowserSidebarRow **rows;
    size_t row_count;
    size_t row_capacity;
    unsigned icon_revision;
    bool collapsed;
    bool narrow;
    bool compact;
    bool name_focused;
    BrowserCommandFn on_command;
    void *data;
};

/** Builds the rail into the active container. tabs, favicons, callbacks and collapsed must be set. */
void browser_sidebar_build(BrowserSidebar *sidebar);

/** Switches between titles and icons at the user's request. */
void browser_sidebar_toggle(BrowserSidebar *sidebar);

/** Rebuilds the list after changes and finishes renaming. narrow forces icons. Call once per frame. */
void browser_sidebar_tick(BrowserSidebar *sidebar, bool narrow);

/** Releases row storage. */
void browser_sidebar_destroy(BrowserSidebar *sidebar);
