#pragma once

#include <stdbool.h>

/** Every action the toolbar, menus, and keyboard can ask of a window. */
typedef enum BrowserCommand {
    BROWSER_COMMAND_NONE,
    BROWSER_COMMAND_NEW_TAB,
    BROWSER_COMMAND_CLOSE_TAB,
    BROWSER_COMMAND_REOPEN_TAB,
    BROWSER_COMMAND_NEXT_TAB,
    BROWSER_COMMAND_PREVIOUS_TAB,
    /* The nine numbered tab commands are contiguous; the ninth selects the last tab. */
    BROWSER_COMMAND_TAB_FIRST,
    BROWSER_COMMAND_TAB_LAST = BROWSER_COMMAND_TAB_FIRST + 8,
    BROWSER_COMMAND_FOCUS_ADDRESS,
    BROWSER_COMMAND_RELOAD,
    BROWSER_COMMAND_STOP,
    BROWSER_COMMAND_BACK,
    BROWSER_COMMAND_FORWARD,
    BROWSER_COMMAND_HOME,
    BROWSER_COMMAND_BOOKMARK,
    BROWSER_COMMAND_BOOKMARKS,
    BROWSER_COMMAND_HISTORY,
    BROWSER_COMMAND_ZOOM_IN,
    BROWSER_COMMAND_ZOOM_OUT,
    BROWSER_COMMAND_ZOOM_RESET,
    BROWSER_COMMAND_TOGGLE_SIDEBAR,
    BROWSER_COMMAND_TOGGLE_MENU,
    BROWSER_COMMAND_COPY_ADDRESS,
    BROWSER_COMMAND_RESET_PERMISSIONS,
    BROWSER_COMMAND_FORGET_PASSWORDS,
    BROWSER_COMMAND_ESCAPE,
} BrowserCommand;

/** Receives a command. Returns false when there was nothing for it to do. */
typedef bool (*BrowserCommandFn)(BrowserCommand command, void *data);

/** Keys without a printable character, in addition to lowercase ASCII. */
enum { BROWSER_KEY_TAB = '\t', BROWSER_KEY_ESCAPE = 27 };

/** Modifier bits; primary is Command on macOS and Control elsewhere. */
enum {
    BROWSER_MOD_PRIMARY = 1u << 0,
    BROWSER_MOD_SHIFT = 1u << 1,
    BROWSER_MOD_CONTROL = 1u << 2,
    BROWSER_MOD_ALT = 1u << 3,
};

/** Returns the command bound to a key and modifiers, or BROWSER_COMMAND_NONE. */
BrowserCommand browser_command_for_key(int key, unsigned modifiers);

/** Returns the displayed shortcut of a command, or "" when it has none. */
const char *browser_command_shortcut(BrowserCommand command);
