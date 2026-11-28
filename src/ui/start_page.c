#include "start_page.h"
#include "site_icon.h"
#include "widgets.h"

#include <ca_icons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Opens a clicked tile or row. */
static void on_link(Ca_Button *button, void *data)
{
    (void)button;
    BrowserStartLink *link = data;
    if (link->url)
        link->start->on_submit(link->url, link->start->data);
}

/** Submits the search field. */
static void on_go(Ca_Button *button, void *data)
{
    (void)button;
    BrowserStartPage *start = data;
    if (*ca_input_text(start->search))
        start->on_submit(ca_input_text(start->search), start->data);
}

/** Stores the address behind the link at index. */
static BrowserStartLink *store(BrowserStartPage *start, size_t index, const char *url)
{
    BrowserStartLink *link = &start->items[index];
    size_t length = strlen(url) + 1;
    char *copy = malloc(length);
    if (!copy)
        return NULL;
    memcpy(copy, url, length);
    free(link->url);
    *link = (BrowserStartLink){.start = start, .url = copy};
    return link;
}

/** Emits the bookmark tiles, newest first. */
static void build_tiles(BrowserStartPage *start)
{
    const BrowserPlaceList *list = &start->places->bookmarks;
    if (!list->count)
        return;
    ca_reconcile_key("bookmarks-heading");
    ca_text(&(Ca_TextDesc){.text = "Bookmarks", .style = "section"});
    ca_reconcile_key("tiles");
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "tiles"});
    for (size_t i = 0; i < list->count && i < BROWSER_START_TILES; ++i) {
        const BrowserPlace *place = &list->items[list->count - 1 - i];
        BrowserStartLink *link = store(start, i, place->url);
        if (!link)
            break;
        char key[24], title[CA_LABEL_TEXT_MAX];
        snprintf(key, sizeof(key), "tile-%zu", i);
        if (*place->title)
            browser_copy_label(title, sizeof(title), place->title);
        else
            browser_display_address(place->url, title, sizeof(title));
        ca_reconcile_key(key);
        ca_btn_begin(&(Ca_BtnDesc){
            .style = "tile", .direction = CA_VERTICAL, .on_click = on_link, .click_data = link,
        });
        ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "tile-badge"});
        browser_site_icon(start->favicons, place->url, title, "tile-icon", "tile-letter");
        ca_div_end();
        ca_text(&(Ca_TextDesc){.text = title, .style = "tile-title"});
        ca_btn_end();
    }
    ca_div_end();
}

/** Emits the most recently visited pages. */
static void build_recent(BrowserStartPage *start)
{
    const BrowserPlaceList *list = &start->places->history;
    if (!list->count)
        return;
    ca_reconcile_key("recent-heading");
    ca_text(&(Ca_TextDesc){.text = "Recently visited", .style = "section"});
    for (size_t i = 0; i < list->count && i < BROWSER_START_RECENT; ++i) {
        const BrowserPlace *place = &list->items[list->count - 1 - i];
        BrowserStartLink *link = store(start, BROWSER_START_TILES + i, place->url);
        if (!link)
            break;
        char key[24], title[CA_LABEL_TEXT_MAX], address[CA_LABEL_TEXT_MAX];
        snprintf(key, sizeof(key), "recent-%zu", i);
        browser_display_address(place->url, address, sizeof(address));
        browser_copy_label(title, sizeof(title), *place->title ? place->title : address);
        ca_reconcile_key(key);
        ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "link-row"});
        ca_btn_begin(&(Ca_BtnDesc){
            .style = "link", .direction = CA_HORIZONTAL, .on_click = on_link, .click_data = link,
        });
        browser_site_icon(start->favicons, place->url, title, "tab-icon", "tab-glyph");
        ca_text(&(Ca_TextDesc){.text = title, .style = "link-title"});
        ca_text(&(Ca_TextDesc){.text = address, .style = "link-url"});
        ca_btn_end();
        ca_div_end();
    }
}

void browser_start_page_build(BrowserStartPage *start)
{
    start->panel = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "start", .hidden = true,
    });
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "centered"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "column"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "start-row"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "start-mark"});
    ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_COMPASS, .style = "start-icon"});
    ca_div_end();
    ca_div_end();
    ca_text(&(Ca_TextDesc){.text = "Causality", .style = "start-title"});
    ca_div_begin(&(Ca_DivDesc){.direction = CA_HORIZONTAL, .style = "search-box"});
    ca_text(&(Ca_TextDesc){.text = CA_ICON_NF_COD_SEARCH, .style = "site-icon"});
    start->search = ca_input(&(Ca_InputDesc){
        .placeholder = "Search or enter a website", .style = "address", .select_on_focus = true,
    });
    browser_button(CA_ICON_NF_COD_ARROW_RIGHT, "tool", "Go", on_go, start);
    ca_div_end();
    start->links = ca_div_begin(&(Ca_DivDesc){.direction = CA_VERTICAL, .style = "start-links"});
    ca_div_end();
    ca_div_end();
    ca_div_end();
    ca_div_end();
}

void browser_start_page_show(BrowserStartPage *start, bool show)
{
    if (!start->panel)
        return;
    ca_set_hidden(start->panel, !show);
    if (!show)
        ca_set_text(start->search, "");
}

void browser_start_page_tick(BrowserStartPage *start, bool visible)
{
    if (!visible || !start->panel)
        return;
    if (ca_input_is_focused(start->search) &&
        (ca_input_key_pressed(start->search, CA_KEY_ENTER) ||
         ca_input_key_pressed(start->search, CA_KEY_KP_ENTER)))
        on_go(NULL, start);
    if (start->built && start->revision == start->places->revision &&
        start->icon_revision == start->favicons->revision)
        return;
    start->built = true;
    start->revision = start->places->revision;
    start->icon_revision = start->favicons->revision;
    ca_reconcile_begin(start->links);
    build_tiles(start);
    build_recent(start);
    ca_div_end();
}

void browser_start_page_destroy(BrowserStartPage *start)
{
    for (size_t i = 0; i < BROWSER_START_TILES + BROWSER_START_RECENT; ++i) {
        free(start->items[i].url);
        start->items[i].url = NULL;
    }
}
