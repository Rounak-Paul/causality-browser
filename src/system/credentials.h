#pragma once

#include <stdbool.h>
#include <stddef.h>

enum { BROWSER_USERNAME_MAX = 256, BROWSER_PASSWORD_MAX = 512 };

/** A saved sign-in for one site. */
typedef struct BrowserCredential {
    char username[BROWSER_USERNAME_MAX];
    char password[BROWSER_PASSWORD_MAX];
} BrowserCredential;

/** Reports whether this platform has a protected store for passwords. */
bool browser_credentials_supported(void);

/**
 * Reads a saved sign-in for origin. With a non-empty username only that account matches;
 * otherwise the most recently saved one is returned.
 */
bool browser_credentials_find(const char *origin, const char *username, BrowserCredential *found);

/** Adds or replaces the password saved for an account at origin. */
bool browser_credentials_save(const char *origin, const BrowserCredential *credential);

/** Removes every password this browser saved. */
bool browser_credentials_clear(void);
