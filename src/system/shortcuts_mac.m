#import <AppKit/AppKit.h>

#include "shortcuts.h"

/** Translates a key event into the browser's command table. */
static BrowserCommand command_for_event(NSEvent *event)
{
    NSEventModifierFlags flags = event.modifierFlags;
    unsigned modifiers = 0;
    if (flags & NSEventModifierFlagCommand) modifiers |= BROWSER_MOD_PRIMARY;
    if (flags & NSEventModifierFlagShift) modifiers |= BROWSER_MOD_SHIFT;
    if (flags & NSEventModifierFlagControl) modifiers |= BROWSER_MOD_CONTROL;
    if (flags & NSEventModifierFlagOption) modifiers |= BROWSER_MOD_ALT;

    int key = 0;
    if (event.keyCode == 53) {
        key = BROWSER_KEY_ESCAPE;
    } else if (event.keyCode == 48) {
        key = BROWSER_KEY_TAB;
    } else {
        NSString *text = event.charactersIgnoringModifiers.lowercaseString;
        if (text.length != 1 || [text characterAtIndex:0] > 126) return BROWSER_COMMAND_NONE;
        key = [text characterAtIndex:0];
        /* Shift changes the character punctuation keys report. */
        if (key == '{') key = '[';
        else if (key == '}') key = ']';
        else if (key == '+') key = '=';
    }
    return browser_command_for_key(key, modifiers);
}

BrowserShortcuts *browser_shortcuts_install(BrowserCommandFn command, void *data)
{
    id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                                       handler:^NSEvent *(NSEvent *event) {
        /* Sheets and system panels keep their own keys. */
        if (event.window.sheetParent || [event.window isKindOfClass:NSPanel.class]) return event;
        BrowserCommand action = command_for_event(event);
        if (action == BROWSER_COMMAND_NONE || !command(action, data)) return event;
        return nil;
    }];
    return monitor ? (__bridge_retained BrowserShortcuts *)monitor : NULL;
}

void browser_shortcuts_remove(BrowserShortcuts *shortcuts)
{
    if (shortcuts) [NSEvent removeMonitor:(__bridge_transfer id)(void *)shortcuts];
}
