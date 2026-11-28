#include "sidebar.h"
#include "site_icon.h"
#include "widgets.h"

#include <ca_icons.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MENU_GROUPS = 8, MENU_ITEMS = MENU_GROUPS + 10 };

/** What a tab's context menu entry does. */
typedef enum TabAction {
    TAB_NONE,
    TAB_NEW,
    TAB_RELOAD,
    TAB_DUPLICATE,
    TAB_NEW_GROUP,
    TAB_MOVE,
    TAB_UNGROUP,
    TAB_CLOSE_OTHERS,
    TAB_CLOSE,
} TabAction;

/** A tab context menu: parallel labels, actions and move destinations. */
typedef struct TabMenu {
    const char *labels[MENU_ITEMS];
    char moves[MENU_GROUPS][BROWSER_GROUP_NAME_MAX + 16];
    TabAction actions[MENU_ITEMS];
    BrowserTabGroup *groups[MENU_ITEMS];
    int count;
} TabMenu;

static const char *group_menu[] = {"New tab in group", "Rename", "-", "Ungroup tabs", "Close group"};

/** Appends one menu entry. */
static void add_entry(TabMenu *menu, const char *label, TabAction action, BrowserTabGroup *group)
{
    menu->labels[menu->count] = label;
    menu->actions[menu->count] = action;
    menu->groups[menu->count] = group;
    ++menu->count;
}

/** Lists the commands that apply to a tab. */
static void tab_menu(const BrowserTab *tab, TabMenu *menu)
{
    menu->count = 0;
    add_entry(menu, "New tab", TAB_NEW, NULL);
    add_entry(menu, "Reload", TAB_RELOAD, NULL);
    add_entry(menu, "Duplicate", TAB_DUPLICATE, NULL);
    add_entry(menu, "-", TAB_NONE, NULL);
    add_entry(menu, "Add to new group", TAB_NEW_GROUP, NULL);
    int moves = 0;
    for (BrowserTabGroup *group = tab->tabs->groups; group && moves < MENU_GROUPS;
         group = group->next) {
        if (group == tab->group)
            continue;
        snprintf(menu->moves[moves], sizeof(menu->moves[moves]), "Move to %s", group->name);
        add_entry(menu, menu->moves[moves++], TAB_MOVE, group);
    }
    if (tab->group)
        add_entry(menu, "Remove from group", TAB_UNGROUP, NULL);
    add_entry(menu, "-", TAB_NONE, NULL);
    add_entry(menu, "Close other tabs", TAB_CLOSE_OTHERS, NULL);
    add_entry(menu, "Close tab", TAB_CLOSE, NULL);
}

/** Starts editing a group's name in place of its heading. */
static void begin_rename(BrowserSidebar *sidebar, BrowserTabGroup *group)
{
    if (sidebar->compact)
        browser_sidebar_toggle(sidebar);
    sidebar->renaming = group;
    sidebar->name = NULL;
    sidebar->name_focused = false;
    sidebar->tabs->list_dirty = true;
    ca_instance_wake();
}

/** Returns the next row record of the list being built, or NULL when out of memory. */
static BrowserSidebarRow *next_row(BrowserSidebar *sidebar, BrowserTab *tab,
                                   BrowserTabGroup *group)
{
    if (sidebar->row_count == sidebar->row_capacity) {
        BrowserSidebarRow **rows = realloc(sidebar->rows,
            (sidebar->row_capacity + 1) * sizeof(*rows));
        if (!rows)
            return NULL;
        sidebar->rows = rows;
        rows[sidebar->row_capacity] = malloc(sizeof(**rows));
        if (!rows[sidebar->row_capacity])
            return NULL;
        ++sidebar->row_capacity;
    }
    BrowserSidebarRow *row = sidebar->rows[sidebar->row_count++];
    *row = (BrowserSidebarRow){.sidebar = sidebar, .tab = tab, .group = group};
    return row;
}

/** Runs a tab context menu entry. */
static void on_tab_menu(int index, void *data)
{
    BrowserSidebarRow *row = data;
    BrowserTab *tab = row->tab;
    TabMenu menu;
    tab_menu(tab, &menu);
    if (index < 0 || index >= menu.count)
        return;
    switch (menu.actions[index]) {
    case TAB_NEW: browser_tabs_new(tab->tabs); break;
    case TAB_RELOAD: browser_tab_reload(tab); break;
    case TAB_DUPLICATE: browser_tabs_duplicate(tab); break;
    case TAB_NEW_GROUP: {
        BrowserTabGroup *group = browser_tabs_create_group(tab->tabs, tab);
        if (group)
            begin_rename(row->sidebar, group);
        break;
    }
    case TAB_MOVE: browser_tabs_move(tab, menu.groups[index]); break;
    case TAB_UNGROUP: browser_tabs_move(tab, NULL); break;
    case TAB_CLOSE_OTHERS: browser_tabs_close_others(tab); break;
    case TAB_CLOSE: browser_tabs_close(tab); break;
    case TAB_NONE: break;
    }
}

/** Runs a group context menu entry. */
static void on_group_menu(int index, void *data)
{
    BrowserSidebarRow *row = data;
    BrowserTabGroup *group = row->group;
    switch (index) {
    case 0: browser_tabs_new_in_group(group); break;
    case 1: begin_rename(row->sidebar, group); break;
    case 3: browser_tabs_ungroup(group); break;
    case 4: browser_tabs_close_group(group); break;
    default: break;
    }
}

/** Activates keyboard selections at once and lets pointer gestures finish first. */
static void on_tab(Ca_Button *button, void *data)
{
    BrowserSidebarRow *row = data;
    if (ca_button_get_click_pos(button, NULL, NULL))
        row->sidebar->pressed = row->tab;
    else
        browser_tabs_show(row->tab);
}

static void on_close_tab(Ca_Button *button, void *data)
{
    (void)button;
    BrowserSidebarRow *row = data;
    browser_tabs_close(row->tab);
}

static void on_group(Ca_Button *button, void *data)
{
    (void)button;
    BrowserSidebarRow *row = data;
    browser_tabs_toggle_group(row->group);
}

static void on_group_add(Ca_Button *button, void *data)
{
    (void)button;
    BrowserSidebarRow *row = data;
    browser_tabs_new_in_group(row->group);
}

/** Runs the command of a fixed sidebar button. */
static void on_nav(Ca_Button *button, void *data)
{
    BrowserSidebar *sidebar = data;
    sidebar->on_command(button == sidebar->new_tab ? BROWSER_COMMAND_NEW_TAB
                        : button == sidebar->bookmarks ? BROWSER_COMMAND_BOOKMARKS
                        : button == sidebar->history ? BROWSER_COMMAND_HISTORY
                        : BROWSER_COMMAND_TOGGLE_SIDEBAR, sidebar->data);
}

/** Tests whether a window-local point lies within a laid-out widget. */
static bool contains(const Ca_Div *item, float x, float y)
{
    float left, top, width, height;
    ca_div_screen_rect(item, &left, &top, &width, &height);
    return x >= left && y >= top && x < left + width && y < top + height;
}

/**
 * Completes a gesture on a tab: a click selects it, and a drop onto a group heading or onto
 * another tab groups it there.
 */
static void on_tab_drop(const Ca_DragEvent *event, void *data)
{
    BrowserSidebarRow *source = data;
    BrowserSidebar *sidebar = source->sidebar;
    BrowserTab *tab = source->tab;
    bool pressed = sidebar->pressed == tab;
    sidebar->pressed = NULL;
    if (fabsf(event->dx) + fabsf(event->dy) < 10.0f) {
        if (pressed)
            browser_tabs_show(tab);
        return;
    }
    if (!contains(sidebar->list, event->x, event->y))
        return;
    for (size_t i = 0; i < sidebar->row_count; ++i) {
        const BrowserSidebarRow *row = sidebar->rows[i];
        if (row->tab == tab || !row->div || !contains(row->div, event->x, event->y))
            continue;
        BrowserTabGroup *group = row->group ? row->group : row->tab->group;
        if (!group)
            group = browser_tabs_create_group(sidebar->tabs, row->tab);
        if (group)
            browser_tabs_move(tab, group);
        return;
    }
}

/** Emits a tab's icon: a waiting dialog, loading, the site's icon, or its initial. */
static void build_icon(BrowserSidebar *sidebar, const BrowserTab *tab)
{
    if (tab->attention || tab->loading || tab->start) {
        ca_text(&(Ca_TextDesc){
            .text = tab->attention ? CA_ICON_NF_COD_BELL
                : tab->loading ? CA_ICON_NF_COD_LOADING : CA_ICON_NF_COD_COMPASS,
            .style = tab->attention ? "tab-glyph attention" : "tab-glyph",
        });
        return;
    }
    browser_site_icon(sidebar->favicons, browser_tab_url(tab), browser_tab_title(tab),
                      "tab-icon", "tab-glyph");
}

/** Emits one tab as a titled row or a compact tile. */
static void build_tab(BrowserSidebar *sidebar, BrowserTab *tab)
{
    BrowserSidebarRow *row = next_row(sidebar, tab, NULL);
    if (!row)
        return;
    char title[CA_LABEL_TEXT_MAX];
    browser_copy_label(title, sizeof(title), browser_tab_title(tab));
    bool active = tab == sidebar->tabs->active;
    ca_reconcile_key(tab->key);
    row->div = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL,
        .style = sidebar->compact ? "tab-slot"
            : active ? (tab->group ? "tab-row grouped active" : "tab-row active")
                     : (tab->group ? "tab-row grouped" : "tab-row"),
        .on_drag_end = on_tab_drop, .drag_data = row, .drag_preview = true,
    });
    Ca_Button *button = ca_btn_begin(&(Ca_BtnDesc){
        .style = !sidebar->compact ? "tab-title" : active ? "tab-tile active" : "tab-tile",
        .direction = CA_HORIZONTAL, .on_click = on_tab, .click_data = row,
    });
    build_icon(sidebar, tab);
    if (!sidebar->compact)
        ca_text(&(Ca_TextDesc){.text = title, .style = "tab-text"});
    ca_btn_end();
    if (sidebar->compact && button)
        ca_tooltip_for_widget(button, &(Ca_TooltipDesc){.text = title});
    if (!sidebar->compact)
        browser_button(CA_ICON_NF_COD_CLOSE, "tab-close", NULL, on_close_tab, row);
    ca_div_end();

    TabMenu menu;
    tab_menu(tab, &menu);
    ca_context_menu(&(Ca_CtxMenuDesc){
        .items = menu.labels, .item_count = menu.count,
        .on_select = on_tab_menu, .select_data = row,
    });
}

/** Emits a group's heading: its name, an editor for it, or a compact folder tile. */
static void build_group(BrowserSidebar *sidebar, BrowserTabGroup *group)
{
    BrowserSidebarRow *row = next_row(sidebar, NULL, group);
    if (!row)
        return;
    ca_reconcile_key(group->key);
    row->div = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = sidebar->compact ? "tab-slot" : "group-row",
    });
    if (sidebar->renaming == group) {
        sidebar->name = ca_input(&(Ca_InputDesc){
            .text = group->name, .style = "group-name", .max_length = BROWSER_GROUP_NAME_MAX,
        });
    } else if (sidebar->compact) {
        Ca_Button *button = browser_button(
            group->collapsed ? CA_ICON_NF_COD_FOLDER : CA_ICON_NF_COD_FOLDER_OPENED,
            "tab-tile", NULL, on_group, row);
        if (button)
            ca_tooltip_for_widget(button, &(Ca_TooltipDesc){.text = group->name});
    } else {
        char label[CA_BUTTON_TEXT_MAX];
        int prefix = snprintf(label, sizeof(label), "%s  ", group->collapsed
            ? CA_ICON_NF_COD_CHEVRON_RIGHT : CA_ICON_NF_COD_CHEVRON_DOWN);
        browser_copy_label(label + prefix, sizeof(label) - (size_t)prefix, group->name);
        browser_button(label, "group-title", NULL, on_group, row);
        browser_button(CA_ICON_NF_COD_ADD, "tab-close", "New tab in group", on_group_add, row);
    }
    ca_div_end();
    ca_context_menu(&(Ca_CtxMenuDesc){
        .items = group_menu,
        .item_count = (int)(sizeof(group_menu) / sizeof(group_menu[0])),
        .on_select = on_group_menu, .select_data = row,
    });
}

/** Rebuilds the list in display order. */
static void build_list(BrowserSidebar *sidebar)
{
    BrowserTabs *tabs = sidebar->tabs;
    sidebar->name = NULL;
    sidebar->row_count = 0;
    ca_reconcile_begin(sidebar->list);
    for (BrowserTab *tab = tabs->first; tab; tab = tab->next) {
        if (!tab->group)
            build_tab(sidebar, tab);
    }
    for (BrowserTabGroup *group = tabs->groups; group; group = group->next) {
        build_group(sidebar, group);
        if (group->collapsed)
            continue;
        for (BrowserTab *tab = tabs->first; tab; tab = tab->next) {
            if (tab->group == group)
                build_tab(sidebar, tab);
        }
    }
    ca_div_end();
    tabs->list_dirty = false;
    tabs->changed = true;
}

/** Applies the compact or titled arrangement to the fixed parts. */
static void apply_layout(BrowserSidebar *sidebar)
{
    sidebar->compact = sidebar->collapsed || sidebar->narrow;
    ca_set_style(sidebar->panel, sidebar->compact ? "sidebar collapsed" : "sidebar");
    ca_set_text(sidebar->new_tab, sidebar->compact
                ? CA_ICON_NF_COD_ADD : CA_ICON_NF_COD_ADD "   New tab");
    ca_set_hidden(sidebar->bookmarks, sidebar->compact);
    ca_set_hidden(sidebar->history, sidebar->compact);
    ca_set_text(sidebar->toggle, sidebar->compact
                ? CA_ICON_NF_COD_CHEVRON_RIGHT : CA_ICON_NF_COD_CHEVRON_LEFT "   Collapse");
    ca_set_disabled(sidebar->toggle, sidebar->narrow);
    sidebar->tabs->list_dirty = true;
}

void browser_sidebar_toggle(BrowserSidebar *sidebar)
{
    sidebar->collapsed = !sidebar->collapsed;
    sidebar->renaming = NULL;
    apply_layout(sidebar);
    sidebar->tabs->changed = true;
    ca_instance_wake();
}

void browser_sidebar_build(BrowserSidebar *sidebar)
{
    sidebar->panel = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "sidebar"});
    sidebar->new_tab = browser_button("", "nav-item", NULL, on_nav, sidebar);
    sidebar->list = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "tab-list"});
    ca_div_end();
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "sidebar-foot"});
    sidebar->bookmarks = browser_button(CA_ICON_NF_COD_BOOKMARK "   Bookmarks", "nav-item",
                                        NULL, on_nav, sidebar);
    sidebar->history = browser_button(CA_ICON_NF_COD_HISTORY "   History", "nav-item",
                                      NULL, on_nav, sidebar);
    sidebar->toggle = browser_button("", "nav-item", NULL, on_nav, sidebar);
    ca_div_end();
    ca_div_end();
    apply_layout(sidebar);
}

/** Commits a rename on Enter or when the editor loses focus, and abandons it with Escape. */
static void finish_rename(BrowserSidebar *sidebar)
{
    if (!sidebar->renaming || !sidebar->name)
        return;
    bool focused = ca_input_is_focused(sidebar->name);
    if (!sidebar->name_focused) {
        ca_input_focus(sidebar->name);
        sidebar->name_focused = true;
        return;
    }
    bool escape = focused && ca_input_key_pressed(sidebar->name, CA_KEY_ESCAPE);
    bool enter = focused && (ca_input_key_pressed(sidebar->name, CA_KEY_ENTER) ||
                             ca_input_key_pressed(sidebar->name, CA_KEY_KP_ENTER));
    if (focused && !enter && !escape)
        return;
    if (!escape)
        browser_tabs_rename_group(sidebar->renaming, ca_input_text(sidebar->name));
    sidebar->renaming = NULL;
    sidebar->tabs->list_dirty = true;
}

void browser_sidebar_tick(BrowserSidebar *sidebar, bool narrow)
{
    if (narrow != sidebar->narrow) {
        sidebar->narrow = narrow;
        sidebar->renaming = NULL;
        apply_layout(sidebar);
    }
    if (sidebar->renaming && sidebar->renaming->removing)
        sidebar->renaming = NULL;
    finish_rename(sidebar);
    if (sidebar->tabs->list_dirty || sidebar->icon_revision != sidebar->favicons->revision) {
        sidebar->icon_revision = sidebar->favicons->revision;
        build_list(sidebar);
    }
}

void browser_sidebar_destroy(BrowserSidebar *sidebar)
{
    for (size_t i = 0; i < sidebar->row_capacity; ++i)
        free(sidebar->rows[i]);
    free(sidebar->rows);
    sidebar->rows = NULL;
    sidebar->row_count = sidebar->row_capacity = 0;
}
