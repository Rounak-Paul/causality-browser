#include "site_icon.h"
#include "widgets.h"

#include <ca_icons.h>
#include <stdio.h>

void browser_site_initial(const char *url, const char *title, char initial[8])
{
    char address[64];
    const char *text = title;
    if (!*text) {
        browser_display_address(url, address, sizeof(address));
        text = address;
    }
    char first = *text;
    if (first >= 'a' && first <= 'z')
        first = (char)(first - 'a' + 'A');
    if ((first >= 'A' && first <= 'Z') || (first >= '0' && first <= '9'))
        snprintf(initial, 8, "%c", first);
    else
        snprintf(initial, 8, "%s", CA_ICON_NF_COD_GLOBE);
}

void browser_site_icon(BrowserFavicons *favicons, const char *url, const char *title,
                       const char *icon_style, const char *letter_style)
{
    Ca_Image *image = browser_favicons_get(favicons, url);
    if (image) {
        ca_image(&(Ca_ImageDesc){.image = image, .style = icon_style});
        return;
    }
    char initial[8];
    browser_site_initial(url, title, initial);
    ca_text(&(Ca_TextDesc){.text = initial, .style = letter_style});
}
