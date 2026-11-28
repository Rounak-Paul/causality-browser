#pragma once

#include <stdint.h>

enum { BROWSER_FAVICON_SIZE = 32 };

/**
 * Receives, on the UI thread, a downloaded icon as BROWSER_FAVICON_SIZE square, straight-alpha
 * RGBA rows, or NULL when it could not be loaded.
 */
typedef void (*BrowserFaviconFn)(const char *host, const uint8_t *rgba, void *data);

/** Downloads and scales the icon at url without cookies, reporting it for host. */
void browser_favicon_fetch(const char *host, const char *url, BrowserFaviconFn done, void *data);

/** Abandons outstanding downloads; no callback runs afterwards. */
void browser_favicon_cancel(void);
