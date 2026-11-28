#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * Writes the user agent product tokens that identify this browser as compatible with the
 * system's WebKit. Returns false when the engine's default user agent should be kept.
 */
bool browser_web_application_name(const char *version, char *output, size_t capacity);

/** Reports whether a window whose top edge spans (x, y, width) can be reached on a screen. */
bool browser_screen_shows(int x, int y, int width);

/**
 * Restores the session cookies saved at path into the engine's cookie store. Call before the
 * first page loads; waits briefly for the store to accept them.
 */
void browser_session_cookies_restore(const char *path);

/**
 * Saves the cookies that would otherwise be discarded on exit to path. With wait, returns
 * only after the file is written or a short timeout passes.
 */
void browser_session_cookies_save(const char *path, bool wait);
