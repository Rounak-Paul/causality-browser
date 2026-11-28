#include "favicons.h"
#include "../system/data_path.h"
#include "../system/favicon.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    HOST_MAX = 256,
    ICON_BYTES = BROWSER_FAVICON_SIZE * BROWSER_FAVICON_SIZE * 4,
};

/** One site's icon and what has been tried to obtain it. */
struct BrowserFavicon {
    BrowserFavicon *next;
    Ca_Image *image;
    char host[HOST_MAX];
    bool loaded;
    bool requested;
};

/* Reports the page's host and its best declared icon, separated by a space. */
static const char icon_script[] =
    "(function(){var links=Array.from(document.querySelectorAll('link[rel~=icon],"
    "link[rel=apple-touch-icon]'));var best=links.find(function(l){return /32x32|64x64/.test("
    "l.getAttribute('sizes')||'')})||links[0];return location.host+' '+(best?best.href:"
    "location.origin+'/favicon.ico')})()";

/** Writes the host and port of an HTTP(S) address. */
static bool host_of(const char *url, char host[HOST_MAX])
{
    const char *start = strncmp(url, "https://", 8) == 0 ? url + 8
        : strncmp(url, "http://", 7) == 0 ? url + 7 : NULL;
    if (!start)
        return false;
    size_t length = strcspn(start, "/?#");
    if (!length || length >= HOST_MAX)
        return false;
    memcpy(host, start, length);
    host[length] = '\0';
    return true;
}

/** Names a host's icon file with a stable hash, keeping arbitrary text out of paths. */
static void icon_file(const char *host, char name[32])
{
    uint64_t hash = 14695981039346656037ull;
    for (const unsigned char *byte = (const unsigned char *)host; *byte; ++byte)
        hash = (hash ^ *byte) * 1099511628211ull;
    snprintf(name, 32, "icon-%016llx", (unsigned long long)hash);
}

/** Writes raw icon pixels. */
static bool write_pixels(FILE *file, const void *data)
{
    return fwrite(data, 1, ICON_BYTES, file) == ICON_BYTES;
}

/** Returns a host's record, creating it and reading any saved icon the first time. */
static BrowserFavicon *record(BrowserFavicons *favicons, const char *host)
{
    BrowserFavicon *icon = favicons->first;
    while (icon && strcmp(icon->host, host) != 0)
        icon = icon->next;
    if (!icon) {
        icon = calloc(1, sizeof(*icon));
        if (!icon)
            return NULL;
        snprintf(icon->host, sizeof(icon->host), "%s", host);
        icon->next = favicons->first;
        favicons->first = icon;
    }
    if (!icon->loaded) {
        icon->loaded = true;
        char name[32];
        icon_file(host, name);
        char path[4096];
        FILE *file = browser_data_path(name, path, sizeof(path)) ? fopen(path, "rb") : NULL;
        if (file) {
            uint8_t pixels[ICON_BYTES];
            if (fread(pixels, 1, sizeof(pixels), file) == sizeof(pixels))
                icon->image = ca_image_create(favicons->instance, pixels, BROWSER_FAVICON_SIZE,
                                              BROWSER_FAVICON_SIZE);
            fclose(file);
        }
    }
    return icon;
}

Ca_Image *browser_favicons_get(BrowserFavicons *favicons, const char *url)
{
    char host[HOST_MAX];
    if (!host_of(url, host))
        return NULL;
    BrowserFavicon *icon = record(favicons, host);
    return icon ? icon->image : NULL;
}

/** Stores a downloaded icon and replaces the displayed one. */
static void on_icon(const char *host, const uint8_t *rgba, void *data)
{
    BrowserFavicons *favicons = data;
    BrowserFavicon *icon = rgba ? record(favicons, host) : NULL;
    if (!icon)
        return;
    Ca_Image *image = ca_image_create(favicons->instance, rgba, BROWSER_FAVICON_SIZE,
                                      BROWSER_FAVICON_SIZE);
    if (!image)
        return;
    /* Widgets still referencing the old image are rebuilt before the next paint, so the
       old one is retained until shutdown rather than destroyed under them. */
    if (icon->image) {
        BrowserFavicon *retired = calloc(1, sizeof(*retired));
        if (retired) {
            retired->image = icon->image;
            retired->loaded = retired->requested = true;
            retired->next = favicons->first;
            favicons->first = retired;
        }
    }
    icon->image = image;
    char name[32];
    icon_file(host, name);
    browser_data_write(name, write_pixels, rgba);
    ++favicons->revision;
    ca_instance_wake();
}

/** Parses the script's JSON string result and starts the download. */
static void on_icon_address(Ca_WebView *view, bool ok, const char *json, void *data)
{
    (void)view;
    BrowserFavicons *favicons = data;
    size_t length = strlen(json);
    if (!ok || length < 2 || json[0] != '"' || json[length - 1] != '"')
        return;
    char *text = malloc(length);
    if (!text)
        return;
    size_t size = 0;
    for (size_t i = 1; i + 1 < length; ++i) {
        if (json[i] == '\\') {
            if (json[i + 1] != '/' && json[i + 1] != '"' && json[i + 1] != '\\') {
                free(text);
                return;
            }
            ++i;
        }
        text[size++] = json[i];
    }
    text[size] = '\0';
    char *address = strchr(text, ' ');
    if (address) {
        *address++ = '\0';
        if (*text && strlen(text) < HOST_MAX)
            browser_favicon_fetch(text, address, on_icon, favicons);
    }
    free(text);
}

void browser_favicons_request(BrowserFavicons *favicons, Ca_WebView *view, const char *url)
{
    char host[HOST_MAX];
    if (!host_of(url, host))
        return;
    BrowserFavicon *icon = record(favicons, host);
    if (!icon || icon->requested)
        return;
    icon->requested = ca_webview_eval(view, icon_script, on_icon_address, favicons);
}

void browser_favicons_destroy(BrowserFavicons *favicons)
{
    browser_favicon_cancel();
    while (favicons->first) {
        BrowserFavicon *icon = favicons->first;
        favicons->first = icon->next;
        if (icon->image)
            ca_image_destroy(favicons->instance, icon->image);
        free(icon);
    }
}
