#include "web_platform.h"

bool browser_web_application_name(const char *version, char *output, size_t capacity)
{
    (void)version;
    (void)output;
    (void)capacity;
    return false;
}

bool browser_screen_shows(int x, int y, int width)
{
    (void)x;
    (void)y;
    (void)width;
    return false;
}

void browser_session_cookies_restore(const char *path)
{
    (void)path;
}

void browser_session_cookies_save(const char *path, bool wait)
{
    (void)path;
    (void)wait;
}
