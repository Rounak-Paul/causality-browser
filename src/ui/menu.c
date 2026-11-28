#include "menu.h"

#include <ca_icons.h>
#include <stdio.h>

#define PERMISSIONS_TEXT "Reset site permissions"
#define PASSWORDS_TEXT "Forget saved passwords"

/** Adds a command row; label receives the row's text widget when not NULL. */
static Ca_Button *item(BrowserMenu *menu, const char *icon, const char *text,
                       BrowserCommand command, Ca_ClickFn click, Ca_Label **label)
{
    Ca_Button *button = ca_btn_begin(&(Ca_BtnDesc){
        .style = "menu-item", .direction = CA_HORIZONTAL, .on_click = click, .click_data = menu,
    });
    ca_text(&(Ca_TextDesc){.text = icon, .style = "menu-icon"});
    Ca_Label *name = ca_text(&(Ca_TextDesc){.text = text, .style = "menu-label"});
    ca_text(&(Ca_TextDesc){.text = browser_command_shortcut(command), .style = "menu-key"});
    ca_btn_end();
    if (label)
        *label = name;
    return button;
}

/** Closes the menu, then runs the command of a navigation row. */
static void run(BrowserMenu *menu, BrowserCommand command)
{
    browser_menu_close(menu);
    menu->on_command(command, menu->data);
}

static void on_new_tab(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_NEW_TAB);
}

static void on_reopen(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_REOPEN_TAB);
}

static void on_bookmark(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_BOOKMARK);
}

static void on_bookmarks(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_BOOKMARKS);
}

static void on_history(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_HISTORY);
}

static void on_home(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_HOME);
}

static void on_copy(Ca_Button *button, void *data)
{
    (void)button;
    run(data, BROWSER_COMMAND_COPY_ADDRESS);
}

static void on_permissions(Ca_Button *button, void *data)
{
    (void)button;
    BrowserMenu *menu = data;
    menu->on_command(BROWSER_COMMAND_RESET_PERMISSIONS, menu->data);
}

/** Removes saved passwords only after a second, confirming click. */
static void on_passwords(Ca_Button *button, void *data)
{
    (void)button;
    BrowserMenu *menu = data;
    if (!menu->confirming) {
        menu->confirming = true;
        ca_set_text(menu->passwords_label, "Click again to remove all");
        return;
    }
    menu->confirming = false;
    menu->on_command(BROWSER_COMMAND_FORGET_PASSWORDS, menu->data);
}

/** Runs a zoom command without closing the menu. */
static void on_zoom(Ca_Button *button, void *data)
{
    BrowserMenu *menu = data;
    menu->on_command(button == menu->zoom_out ? BROWSER_COMMAND_ZOOM_OUT
                     : button == menu->zoom_in ? BROWSER_COMMAND_ZOOM_IN
                     : BROWSER_COMMAND_ZOOM_RESET, menu->data);
}

static void on_theme(Ca_Button *button, void *data)
{
    BrowserMenu *menu = data;
    for (BrowserTheme theme = 0; theme < BROWSER_THEME_COUNT; ++theme) {
        if (button == menu->themes[theme])
            menu->on_theme(theme, menu->data);
    }
}

/** Adds a separator. */
static void rule(void)
{
    ca_div_begin(&(Ca_DivDesc){.style = "menu-rule"});
    ca_div_end();
}

void browser_menu_build(BrowserMenu *menu, BrowserTheme theme, bool passwords, bool permissions)
{
    menu->row = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "overlay-row menu-anchor", .hidden = true,
        .no_hover = true, .position = CA_POSITION_ABSOLUTE, .z_index = 30,
    });
    ca_div_begin(&(Ca_DivDesc){
        .direction = CA_HORIZONTAL, .style = "menu-span", .no_hover = true,
    });
    menu->panel = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "popover menu", .floating = true,
    });
    item(menu, CA_ICON_NF_COD_ADD, "New tab", BROWSER_COMMAND_NEW_TAB, on_new_tab, NULL);
    menu->reopen = item(menu, CA_ICON_NF_COD_DISCARD, "Reopen closed tab",
                        BROWSER_COMMAND_REOPEN_TAB, on_reopen, NULL);
    rule();
    menu->bookmark = item(menu, CA_ICON_NF_COD_STAR_EMPTY, "Bookmark this page",
                          BROWSER_COMMAND_BOOKMARK, on_bookmark, &menu->bookmark_label);
    item(menu, CA_ICON_NF_COD_BOOKMARK, "Bookmarks", BROWSER_COMMAND_BOOKMARKS,
         on_bookmarks, NULL);
    item(menu, CA_ICON_NF_COD_HISTORY, "History", BROWSER_COMMAND_HISTORY, on_history, NULL);
    rule();
    menu->home = item(menu, CA_ICON_NF_COD_HOME, "Start Page", BROWSER_COMMAND_HOME,
                      on_home, NULL);
    menu->copy = item(menu, CA_ICON_NF_COD_LINK, "Copy page address",
                      BROWSER_COMMAND_COPY_ADDRESS, on_copy, NULL);
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "menu-row"});
    ca_text(&(Ca_TextDesc){.text = "Zoom", .style = "menu-label"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "segment"});
    menu->zoom_out = ca_btn_begin(&(Ca_BtnDesc){
        .text = CA_ICON_NF_COD_REMOVE, .style = "tool", .on_click = on_zoom, .click_data = menu,
    });
    ca_btn_end();
    menu->zoom_value = ca_btn_begin(&(Ca_BtnDesc){
        .text = "100%", .style = "tool zoom-value", .on_click = on_zoom, .click_data = menu,
    });
    ca_btn_end();
    menu->zoom_in = ca_btn_begin(&(Ca_BtnDesc){
        .text = CA_ICON_NF_COD_ADD, .style = "tool", .on_click = on_zoom, .click_data = menu,
    });
    ca_btn_end();
    ca_div_end();
    ca_div_end();
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "menu-row"});
    ca_text(&(Ca_TextDesc){.text = "Theme", .style = "menu-label"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "segment"});
    for (BrowserTheme choice = 0; choice < BROWSER_THEME_COUNT; ++choice) {
        menu->themes[choice] = ca_btn_begin(&(Ca_BtnDesc){
            .text = browser_theme_name(choice), .style = "choice",
            .on_click = on_theme, .click_data = menu,
        });
        ca_btn_end();
    }
    ca_div_end();
    ca_div_end();
    if (permissions || passwords)
        rule();
    if (permissions)
        menu->permissions = item(menu, CA_ICON_NF_COD_SHIELD, PERMISSIONS_TEXT,
                                 BROWSER_COMMAND_RESET_PERMISSIONS, on_permissions,
                                 &menu->permissions_label);
    if (passwords)
        menu->passwords = item(menu, CA_ICON_NF_COD_KEY, PASSWORDS_TEXT,
                               BROWSER_COMMAND_FORGET_PASSWORDS, on_passwords,
                               &menu->passwords_label);
    ca_div_end();
    ca_div_end();
    ca_div_end();
    browser_menu_set_theme(menu, theme);
}

void browser_menu_open(BrowserMenu *menu, const BrowserMenuState *state)
{
    menu->open = true;
    ca_set_disabled(menu->bookmark, !state->bookmarkable);
    ca_set_text(menu->bookmark_label,
                state->bookmarked ? "Remove bookmark" : "Bookmark this page");
    ca_set_disabled(menu->copy, !state->copyable);
    ca_set_disabled(menu->reopen, !state->reopenable);
    ca_set_hidden(menu->row, false);
}

void browser_menu_close(BrowserMenu *menu)
{
    if (!menu->open)
        return;
    menu->open = false;
    menu->confirming = false;
    if (menu->permissions_label)
        ca_set_text(menu->permissions_label, PERMISSIONS_TEXT);
    if (menu->passwords_label)
        ca_set_text(menu->passwords_label, PASSWORDS_TEXT);
    ca_set_hidden(menu->row, true);
}

bool browser_menu_contains(const BrowserMenu *menu, float x, float y)
{
    if (!menu->open)
        return false;
    float left, top, width, height;
    ca_div_screen_rect(menu->panel, &left, &top, &width, &height);
    return x >= left && y >= top && x < left + width && y < top + height;
}

void browser_menu_set_zoom(BrowserMenu *menu, int percent, bool can_shrink, bool can_grow)
{
    if (!menu->panel)
        return;
    char label[16];
    snprintf(label, sizeof(label), "%d%%", percent);
    ca_set_text(menu->zoom_value, label);
    ca_set_disabled(menu->zoom_out, !can_shrink);
    ca_set_disabled(menu->zoom_in, !can_grow);
}

void browser_menu_set_theme(BrowserMenu *menu, BrowserTheme theme)
{
    for (BrowserTheme choice = 0; choice < BROWSER_THEME_COUNT; ++choice) {
        if (menu->themes[choice])
            ca_set_style(menu->themes[choice], choice == theme ? "choice selected" : "choice");
    }
}

void browser_menu_report(BrowserMenu *menu, BrowserCommand command, const char *message)
{
    Ca_Label *label = command == BROWSER_COMMAND_RESET_PERMISSIONS
        ? menu->permissions_label : menu->passwords_label;
    if (label)
        ca_set_text(label, message);
}
