#pragma once

#include <ca_webview.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct BrowserFavicon BrowserFavicon;

/** Site icons by host, kept on disk between launches. revision advances as icons arrive. */
typedef struct BrowserFavicons {
    Ca_Instance *instance;
    BrowserFavicon *first;
    unsigned revision;
} BrowserFavicons;

/** Returns the icon of an address's site, or NULL while none is known. */
Ca_Image *browser_favicons_get(BrowserFavicons *favicons, const char *url);

/** Asks a loaded page for its icon and downloads it, once per site and launch. */
void browser_favicons_request(BrowserFavicons *favicons, Ca_WebView *view, const char *url);

/** Releases every icon. Call before the Causality instance is destroyed. */
void browser_favicons_destroy(BrowserFavicons *favicons);
