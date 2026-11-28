#include "commands.h"

#include <ca_icons.h>
#include <stddef.h>

#ifdef __APPLE__
#define PRIMARY_TEXT CA_ICON_NF_MD_APPLE_KEYBOARD_COMMAND " "
#define SHIFT_TEXT CA_ICON_NF_MD_APPLE_KEYBOARD_SHIFT " "
#else
#define PRIMARY_TEXT "Ctrl+"
#define SHIFT_TEXT "Shift+"
#endif

/** One key binding and, for the binding shown in menus, its label. */
typedef struct Binding {
    int key;
    unsigned modifiers;
    BrowserCommand command;
    const char *label;
} Binding;

#define P BROWSER_MOD_PRIMARY
#define PS (BROWSER_MOD_PRIMARY | BROWSER_MOD_SHIFT)

static const Binding bindings[] = {
    {'t', P, BROWSER_COMMAND_NEW_TAB, PRIMARY_TEXT "T"},
    {'w', P, BROWSER_COMMAND_CLOSE_TAB, PRIMARY_TEXT "W"},
    {'t', PS, BROWSER_COMMAND_REOPEN_TAB, SHIFT_TEXT PRIMARY_TEXT "T"},
    {']', PS, BROWSER_COMMAND_NEXT_TAB, NULL},
    {'[', PS, BROWSER_COMMAND_PREVIOUS_TAB, NULL},
    {BROWSER_KEY_TAB, BROWSER_MOD_CONTROL, BROWSER_COMMAND_NEXT_TAB, NULL},
    {BROWSER_KEY_TAB, BROWSER_MOD_CONTROL | BROWSER_MOD_SHIFT, BROWSER_COMMAND_PREVIOUS_TAB, NULL},
    {'l', P, BROWSER_COMMAND_FOCUS_ADDRESS, PRIMARY_TEXT "L"},
    {'r', P, BROWSER_COMMAND_RELOAD, PRIMARY_TEXT "R"},
    {'[', P, BROWSER_COMMAND_BACK, PRIMARY_TEXT "["},
    {']', P, BROWSER_COMMAND_FORWARD, PRIMARY_TEXT "]"},
    {'h', PS, BROWSER_COMMAND_HOME, SHIFT_TEXT PRIMARY_TEXT "H"},
    {'d', P, BROWSER_COMMAND_BOOKMARK, PRIMARY_TEXT "D"},
    {'b', PS, BROWSER_COMMAND_BOOKMARKS, SHIFT_TEXT PRIMARY_TEXT "B"},
    {'y', P, BROWSER_COMMAND_HISTORY, PRIMARY_TEXT "Y"},
    {'=', P, BROWSER_COMMAND_ZOOM_IN, PRIMARY_TEXT "+"},
    {'=', PS, BROWSER_COMMAND_ZOOM_IN, NULL},
    {'-', P, BROWSER_COMMAND_ZOOM_OUT, PRIMARY_TEXT "-"},
    {'0', P, BROWSER_COMMAND_ZOOM_RESET, PRIMARY_TEXT "0"},
    {'\\', P, BROWSER_COMMAND_TOGGLE_SIDEBAR, PRIMARY_TEXT "\\"},
    {BROWSER_KEY_ESCAPE, 0, BROWSER_COMMAND_ESCAPE, NULL},
};

BrowserCommand browser_command_for_key(int key, unsigned modifiers)
{
    if (modifiers == P && key >= '1' && key <= '9')
        return (BrowserCommand)(BROWSER_COMMAND_TAB_FIRST + (key - '1'));
    for (size_t i = 0; i < sizeof(bindings) / sizeof(bindings[0]); ++i) {
        if (bindings[i].key == key && bindings[i].modifiers == modifiers)
            return bindings[i].command;
    }
    return BROWSER_COMMAND_NONE;
}

const char *browser_command_shortcut(BrowserCommand command)
{
    for (size_t i = 0; i < sizeof(bindings) / sizeof(bindings[0]); ++i) {
        if (bindings[i].command == command && bindings[i].label)
            return bindings[i].label;
    }
    return "";
}
