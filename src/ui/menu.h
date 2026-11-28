#pragma once

#include "../appearance/theme.h"
#include "../browser/commands.h"

#include <causality.h>

/** The browser menu, a panel floating over the page. */
typedef struct BrowserMenu {
    Ca_Div *row;
    Ca_Div *panel;
    Ca_Button *bookmark;
    Ca_Button *reopen;
    Ca_Button *copy;
    Ca_Button *home;
    Ca_Button *permissions;
    Ca_Button *passwords;
    Ca_Label *bookmark_label;
    Ca_Label *permissions_label;
    Ca_Label *passwords_label;
    Ca_Button *zoom_out;
    Ca_Button *zoom_value;
    Ca_Button *zoom_in;
    Ca_Button *themes[BROWSER_THEME_COUNT];
    bool open;
    bool confirming;
    BrowserCommandFn on_command;
    void (*on_theme)(BrowserTheme theme, void *data);
    void *data;
} BrowserMenu;

/** What the menu's commands currently apply to. */
typedef struct BrowserMenuState {
    bool bookmarkable;
    bool bookmarked;
    bool copyable;
    bool reopenable;
} BrowserMenuState;

/** Builds the hidden panel into the active container. Callbacks must be set. */
void browser_menu_build(BrowserMenu *menu, BrowserTheme theme, bool passwords, bool permissions);

/** Opens the menu with commands enabled for state. */
void browser_menu_open(BrowserMenu *menu, const BrowserMenuState *state);

/** Closes the menu and resets its confirmations. */
void browser_menu_close(BrowserMenu *menu);

/** Reports whether a window-local point lies inside the open panel. */
bool browser_menu_contains(const BrowserMenu *menu, float x, float y);

/** Shows the page zoom percentage and which directions remain. */
void browser_menu_set_zoom(BrowserMenu *menu, int percent, bool can_shrink, bool can_grow);

/** Highlights the selected theme. */
void browser_menu_set_theme(BrowserMenu *menu, BrowserTheme theme);

/** Replaces the label of a data command to report its outcome until the menu closes. */
void browser_menu_report(BrowserMenu *menu, BrowserCommand command, const char *message);
