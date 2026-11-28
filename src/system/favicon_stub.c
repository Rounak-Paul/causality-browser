#include "favicon.h"

#include <stddef.h>

void browser_favicon_fetch(const char *host, const char *url, BrowserFaviconFn done, void *data)
{
    (void)url;
    done(host, NULL, data);
}

void browser_favicon_cancel(void)
{
}
