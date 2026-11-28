#include "credentials.h"

bool browser_credentials_supported(void)
{
    return false;
}

bool browser_credentials_find(const char *origin, const char *username, BrowserCredential *found)
{
    (void)origin;
    (void)username;
    (void)found;
    return false;
}

bool browser_credentials_save(const char *origin, const BrowserCredential *credential)
{
    (void)origin;
    (void)credential;
    return false;
}

bool browser_credentials_clear(void)
{
    return false;
}
