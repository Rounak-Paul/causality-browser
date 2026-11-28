#pragma once

#include "../browser/favicons.h"

/**
 * Adds a site's icon to the active container, or the initial of its title when none is known.
 * icon_style and letter_style class the two forms.
 */
void browser_site_icon(BrowserFavicons *favicons, const char *url, const char *title,
                       const char *icon_style, const char *letter_style);

/** Writes the uppercase initial that stands for a page, or a globe when it has none. */
void browser_site_initial(const char *url, const char *title, char initial[8]);
