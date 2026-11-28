#pragma once

#include "../browser/commands.h"

typedef struct BrowserShortcuts BrowserShortcuts;

/**
 * Runs browser commands for shortcuts pressed while a web page has keyboard focus, where the
 * platform's engine would otherwise keep them. Returns NULL where the window already sees them.
 */
BrowserShortcuts *browser_shortcuts_install(BrowserCommandFn command, void *data);

/** Stops routing shortcuts and releases the binding. */
void browser_shortcuts_remove(BrowserShortcuts *shortcuts);
