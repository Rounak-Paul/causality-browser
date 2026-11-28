#include "shortcuts.h"

#include <stddef.h>

BrowserShortcuts *browser_shortcuts_install(BrowserCommandFn command, void *data)
{
    (void)command;
    (void)data;
    return NULL;
}

void browser_shortcuts_remove(BrowserShortcuts *shortcuts)
{
    (void)shortcuts;
}
