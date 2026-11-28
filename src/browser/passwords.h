#pragma once

#include "../system/credentials.h"

#include <ca_webview.h>

enum { BROWSER_ORIGIN_MAX = 256 };

/** Offers to save sign-ins and fills saved ones, using a script isolated from pages. */
typedef struct BrowserPasswords {
    Ca_Div *card;
    Ca_Label *title;
    Ca_Label *question;
    BrowserCredential pending;
    char pending_origin[BROWSER_ORIGIN_MAX];
    const Ca_WebView *typed_view;
    char typed_origin[BROWSER_ORIGIN_MAX];
    char typed_username[BROWSER_USERNAME_MAX];
    void (*on_error)(const char *message, void *data);
    void *data;
} BrowserPasswords;

/** Returns the page script to isolate in each web view, or NULL without a password store. */
const char *browser_passwords_script(void);

/** Builds the hidden save card, which floats above the page, into the active container. */
void browser_passwords_build(BrowserPasswords *passwords);

/** Handles a message the isolated script sent from a page at origin in view. */
void browser_passwords_receive(BrowserPasswords *passwords, Ca_WebView *view,
                               const char *origin, const char *message);

/** Erases passwords held in memory. */
void browser_passwords_destroy(BrowserPasswords *passwords);
