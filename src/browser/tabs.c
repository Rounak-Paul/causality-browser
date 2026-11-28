#include "tabs.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** A tab waiting to be created once input and page callbacks have returned. */
struct BrowserTabRequest {
    BrowserTabRequest *next;
    BrowserTabGroup *group;
    BrowserTab *opener;
    Ca_WebViewPopup *popup;
    char *url;
    const char *title;
    const unsigned char *state;
    size_t state_size;
    size_t zoom;
    bool select;
    bool deferred;
};

/** Frees a request, closing its page if no tab claimed it. */
static void free_request(BrowserTabRequest *request)
{
    ca_webview_popup_discard(request->popup);
    free(request->url);
    free(request);
}

/**
 * Appends a tab request and wakes the frame loop. Takes ownership of popup, and copies url,
 * which may be NULL for the Start Page.
 */
static void queue_tab(BrowserTabs *tabs, BrowserTabGroup *group, BrowserTab *opener,
                      Ca_WebViewPopup *popup, const char *url, bool select)
{
    BrowserTabRequest *request = calloc(1, sizeof(*request));
    if (request && url && !popup) {
        size_t length = strlen(url) + 1;
        request->url = malloc(length);
        if (request->url)
            memcpy(request->url, url, length);
    }
    if (!request || (url && !popup && !request->url)) {
        free(request);
        ca_webview_popup_discard(popup);
        tabs->on_error("Could not create a tab.", tabs->data);
        return;
    }
    request->group = group;
    request->opener = opener;
    request->popup = popup;
    request->select = select;
    request->zoom = BROWSER_DEFAULT_ZOOM;
    BrowserTabRequest **tail = &tabs->requests;
    while (*tail)
        tail = &(*tail)->next;
    *tail = request;
    ca_instance_wake();
}

/** Replaces *target with a copy of text, keeping the old value when out of memory. */
static bool replace_text(char **target, const char *text)
{
    if (*target && strcmp(*target, text) == 0)
        return false;
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (!copy)
        return false;
    memcpy(copy, text, length);
    free(*target);
    *target = copy;
    return true;
}

/** Releases a tab's retained strings and storage. */
static void free_tab(BrowserTab *tab)
{
    free(tab->error);
    free(tab->url);
    free(tab->title);
    free(tab->state);
    free(tab);
}

/** Loads a restored tab, with its page history when possible, the first time it is shown. */
static void load_deferred(BrowserTab *tab)
{
    if (!tab->unloaded)
        return;
    tab->unloaded = false;
    bool restored = ca_webview_restore_state(tab->view, tab->state, tab->state_size);
    free(tab->state);
    tab->state = NULL;
    tab->state_size = 0;
    if (!restored && !ca_webview_load_url(tab->view, browser_tab_url(tab)))
        replace_text(&tab->error, "The saved page could not be opened.");
}

const char *browser_tab_url(const BrowserTab *tab)
{
    return tab->url ? tab->url : "";
}

const char *browser_tab_title(const BrowserTab *tab)
{
    const char *title = ca_webview_title(tab->view);
    if (!*title && tab->title && (tab->unloaded || tab->loading || tab->error))
        title = tab->title;
    return *title ? title : tab->start ? "New Tab" : browser_tab_url(tab);
}

/** Shows only the active document and refreshes its shared chrome. */
static void select_tab(BrowserTabs *tabs, BrowserTab *tab)
{
    if (tabs->active == tab)
        return;
    if (tabs->active) {
        ca_webview_blur(tabs->active->view);
        ca_set_hidden(tabs->active->frame, true);
    }
    tabs->active = tab;
    tab->attention = false;
    load_deferred(tab);
    browser_tabs_show_start(tabs, tab->start);
    tabs->list_dirty = true;
    tabs->on_select(tabs->data);
}

void browser_tabs_show_start(BrowserTabs *tabs, bool start)
{
    BrowserTab *tab = tabs->active;
    if (!tab)
        return;
    tab->start = start;
    ca_set_hidden(tabs->pages, start);
    if (tab->frame)
        ca_set_hidden(tab->frame, start);
}

/** Queues the window a page asked for, unless its address is one the browser refuses. */
static void open_window(BrowserTab *tab, const Ca_WebViewEvent *event)
{
    BrowserTabs *tabs = tab->tabs;
    bool blank = !*event->detail || strcmp(event->detail, BROWSER_START_URL) == 0;
    bool allowed = blank || tabs->allow_navigation(tab->view, event->detail, NULL);
    if (!allowed || (!event->popup && blank)) {
        ca_webview_popup_discard(event->popup);
        return;
    }
    queue_tab(tabs, tab->group, tab, event->popup, event->detail, tab == tabs->active);
}

/** Records page state and forwards events from the selected tab. */
static void on_tab_event(Ca_WebView *view, const Ca_WebViewEvent *event, void *data)
{
    BrowserTab *tab = data;
    BrowserTabs *tabs = tab->tabs;
    tab->loading = event->loading;
    if (*event->url && replace_text(&tab->url, event->url)) {
        /* A title belongs to one address; the new document reports its own. */
        if (!*event->title) {
            free(tab->title);
            tab->title = NULL;
        }
        tabs->list_dirty = true;
    }
    if (*event->title)
        replace_text(&tab->title, event->title);
    switch (event->type) {
    case CA_WEBVIEW_EVENT_URL_CHANGED:
        if (*event->url)
            tab->start = !tab->scripted && strcmp(event->url, BROWSER_START_URL) == 0;
        tabs->list_dirty = true;
        break;
    case CA_WEBVIEW_EVENT_TITLE_CHANGED:
        tabs->list_dirty = true;
        break;
    case CA_WEBVIEW_EVENT_LOAD_STARTED:
    case CA_WEBVIEW_EVENT_LOAD_FINISHED:
        free(tab->error);
        tab->error = NULL;
        break;
    case CA_WEBVIEW_EVENT_LOAD_FAILED:
    case CA_WEBVIEW_EVENT_PROCESS_TERMINATED:
        replace_text(&tab->error, event->type == CA_WEBVIEW_EVENT_PROCESS_TERMINATED
            ? "The page process exited. Reload to try again."
            : *event->detail ? event->detail : "The page could not load.");
        break;
    case CA_WEBVIEW_EVENT_NEW_WINDOW:
        open_window(tab, event);
        return;
    case CA_WEBVIEW_EVENT_CLOSE_REQUESTED:
        tab->closing = true;
        return;
    case CA_WEBVIEW_EVENT_DIALOG_PENDING:
        if (tab != tabs->active) {
            tab->attention = true;
            tabs->list_dirty = true;
        }
        return;
    case CA_WEBVIEW_EVENT_ISOLATED_MESSAGE:
    case CA_WEBVIEW_EVENT_NOTIFICATION:
        tabs->on_event(tab, event, tabs->data);
        return;
    case CA_WEBVIEW_EVENT_DOWNLOAD_STARTED:
        /* A window opened only to start a download has no page to keep open. */
        if (tab->scripted && (!*event->url || strcmp(event->url, BROWSER_START_URL) == 0))
            tab->closing = true;
        break;
    default:
        break;
    }
    tabs->on_event(tab, event, tabs->data);
}

/** Reuses keyed WebView wrappers and mounts the newly appended tab. */
static void sync_pages(BrowserTabs *tabs, BrowserTab *added, const char *url,
                       Ca_WebViewPopup *popup)
{
    ca_reconcile_begin(tabs->pages);
    for (BrowserTab *tab = tabs->first; tab; tab = tab->next) {
        ca_reconcile_key(tab->key);
        tab->frame = ca_div_begin(&(Ca_DivDesc){
            .direction = CA_VERTICAL, .style = "page-frame", .clip_content = true,
            .hidden = tab != tabs->active || tab->start,
        });
        tab->view = ca_webview(&(Ca_WebViewDesc){
            .url = tab == added ? url : NULL, .popup = tab == added ? popup : NULL, .style = "page", .id = "document",
            .on_event = on_tab_event, .on_navigate = tabs->allow_navigation, .user_data = tab,
            .application_name = tabs->application_name,
            .isolated_script = tabs->isolated_script,
        });
        ca_div_end();
    }
    ca_div_end();
}

/** Creates a tab for a request, consuming its page. Selects it when the request asks to. */
static BrowserTab *add_tab(BrowserTabs *tabs, BrowserTabRequest *request)
{
    BrowserTab *tab = calloc(1, sizeof(*tab));
    if (!tab) {
        tabs->on_error("Could not create a tab.", tabs->data);
        return NULL;
    }
    const char *url = request->url ? request->url : BROWSER_START_URL;
    tab->tabs = tabs;
    tab->group = request->group;
    tab->opener = request->opener;
    tab->zoom = request->zoom;
    tab->unloaded = request->deferred;
    if (request->url)
        replace_text(&tab->url, request->url);
    if (request->title && *request->title)
        replace_text(&tab->title, request->title);
    if (request->deferred && request->state_size) {
        tab->state = malloc(request->state_size);
        if (tab->state) {
            memcpy(tab->state, request->state, request->state_size);
            tab->state_size = request->state_size;
        }
    }
    tab->scripted = request->popup != NULL;
    tab->start = !tab->scripted && strcmp(url, BROWSER_START_URL) == 0;
    snprintf(tab->key, sizeof(tab->key), "tab-%" PRIu64, ++tabs->next_key);
    BrowserTab **tail = &tabs->first;
    while (*tail)
        tail = &(*tail)->next;
    *tail = tab;
    Ca_WebViewPopup *popup = request->popup;
    request->popup = NULL;
    sync_pages(tabs, tab, request->deferred ? NULL : url, popup);
    if (!tab->view) {
        ca_div_destroy(tab->frame);
        *tail = NULL;
        free_tab(tab);
        tabs->on_error("Could not open the native WebView.", tabs->data);
        return NULL;
    }
    if (tab->scripted && *ca_webview_url(tab->view))
        replace_text(&tab->url, ca_webview_url(tab->view));
    if (tab->group && request->select)
        tab->group->collapsed = false;
    tabs->list_dirty = true;
    if (request->select)
        select_tab(tabs, tab);
    return tab;
}

/** Keeps the address of a closed web page so it can be reopened. */
static void remember_closed(BrowserTabs *tabs, BrowserTab *tab)
{
    const char *url = browser_tab_url(tab);
    if (tab->start || (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0))
        return;
    if (tabs->closed_count == BROWSER_CLOSED_TABS) {
        free(tabs->closed[0]);
        memmove(tabs->closed, tabs->closed + 1,
                (BROWSER_CLOSED_TABS - 1) * sizeof(tabs->closed[0]));
        --tabs->closed_count;
    }
    tabs->closed[tabs->closed_count] = tab->url;
    tab->url = NULL;
    ++tabs->closed_count;
}

/**
 * Closes a tab. A closed active tab gives way to its opener, then a neighbor, and the last
 * tab is replaced with a fresh Start Page.
 */
static void close_tab(BrowserTabs *tabs, BrowserTab *tab)
{
    if (tabs->active == tab) {
        BrowserTab *replacement = tab->opener ? tab->opener : tab->next;
        for (BrowserTab *other = tabs->first; !replacement && other; other = other->next) {
            if (other->next == tab)
                replacement = other;
        }
        if (replacement) {
            select_tab(tabs, replacement);
        } else {
            BrowserTabRequest blank = {.zoom = BROWSER_DEFAULT_ZOOM, .select = true};
            if (!add_tab(tabs, &blank))
                return;
        }
    }
    remember_closed(tabs, tab);
    BrowserTab **link = &tabs->first;
    while (*link != tab)
        link = &(*link)->next;
    *link = tab->next;
    for (BrowserTab *other = tabs->first; other; other = other->next) {
        if (other->opener == tab)
            other->opener = NULL;
    }
    for (BrowserTabRequest *request = tabs->requests; request; request = request->next) {
        if (request->opener == tab)
            request->opener = NULL;
    }
    ca_div_destroy(tab->frame);
    free_tab(tab);
    tabs->list_dirty = true;
}

/** Appends a group, reporting allocation failure. */
static BrowserTabGroup *create_group(BrowserTabs *tabs, const char *name, size_t length)
{
    BrowserTabGroup *group = calloc(1, sizeof(*group));
    if (!group) {
        tabs->on_error("Could not create a tab group.", tabs->data);
        return NULL;
    }
    group->tabs = tabs;
    snprintf(group->key, sizeof(group->key), "group-%" PRIu64, ++tabs->next_key);
    memcpy(group->name, name, length);
    BrowserTabGroup **tail = &tabs->groups;
    while (*tail)
        tail = &(*tail)->next;
    *tail = group;
    return group;
}

/* ---- Commands ---- */

void browser_tabs_new(BrowserTabs *tabs)
{
    if (tabs->active)
        queue_tab(tabs, NULL, NULL, NULL, NULL, true);
}

void browser_tabs_new_in_group(BrowserTabGroup *group)
{
    queue_tab(group->tabs, group, NULL, NULL, NULL, true);
}

void browser_tabs_duplicate(BrowserTab *tab)
{
    const char *url = browser_tab_url(tab);
    bool web = !tab->start &&
        (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0);
    queue_tab(tab->tabs, tab->group, tab, NULL, web ? url : NULL, true);
}

bool browser_tabs_can_reopen(const BrowserTabs *tabs)
{
    return tabs->closed_count > 0;
}

bool browser_tabs_reopen(BrowserTabs *tabs)
{
    if (!tabs->active || !tabs->closed_count)
        return false;
    char *url = tabs->closed[--tabs->closed_count];
    queue_tab(tabs, NULL, NULL, NULL, url, true);
    free(url);
    return true;
}

void browser_tabs_close(BrowserTab *tab)
{
    tab->closing = true;
    ca_instance_wake();
}

void browser_tabs_close_others(BrowserTab *keep)
{
    browser_tabs_show(keep);
    for (BrowserTab *tab = keep->tabs->first; tab; tab = tab->next)
        tab->closing = tab != keep;
}

void browser_tabs_close_group(BrowserTabGroup *group)
{
    for (BrowserTab *tab = group->tabs->first; tab; tab = tab->next) {
        if (tab->group == group)
            tab->closing = true;
    }
    browser_tabs_ungroup(group);
}

size_t browser_tabs_ordered(const BrowserTabs *tabs, BrowserTab **order, size_t capacity)
{
    size_t count = 0;
    const BrowserTabGroup *group = NULL;
    do {
        for (BrowserTab *tab = tabs->first; tab && count < capacity; tab = tab->next) {
            if (tab->group == group)
                order[count++] = tab;
        }
        group = group ? group->next : tabs->groups;
    } while (group);
    return count;
}

/** Selects the tab a number of places from the first in display order, or relative to the active one. */
static void show_at(BrowserTabs *tabs, long index, bool relative)
{
    size_t total = 0;
    for (BrowserTab *tab = tabs->first; tab; tab = tab->next)
        ++total;
    BrowserTab **order = total ? malloc(total * sizeof(*order)) : NULL;
    if (!order)
        return;
    long count = (long)browser_tabs_ordered(tabs, order, total);
    if (relative) {
        long current = 0;
        while (current < count - 1 && order[current] != tabs->active)
            ++current;
        index = (current + index + count) % count;
    } else if (index < 0 || index >= count) {
        index = count - 1;
    }
    browser_tabs_show(order[index]);
    free(order);
}

void browser_tabs_step(BrowserTabs *tabs, int direction)
{
    show_at(tabs, direction, true);
}

void browser_tabs_show_index(BrowserTabs *tabs, long index)
{
    show_at(tabs, index, false);
}

void browser_tabs_show(BrowserTab *tab)
{
    tab->requested = true;
    ca_instance_wake();
}

/* ---- Groups ---- */

BrowserTabGroup *browser_tabs_create_group(BrowserTabs *tabs, BrowserTab *first_member)
{
    char name[BROWSER_GROUP_NAME_MAX + 1];
    size_t number = 1;
    for (const BrowserTabGroup *group = tabs->groups; group; group = group->next)
        ++number;
    snprintf(name, sizeof(name), "Group %zu", number);
    BrowserTabGroup *group = create_group(tabs, name, strlen(name));
    if (group && first_member)
        browser_tabs_move(first_member, group);
    return group;
}

void browser_tabs_move(BrowserTab *tab, BrowserTabGroup *group)
{
    tab->group = group;
    if (group)
        group->collapsed = false;
    tab->tabs->list_dirty = true;
    ca_instance_wake();
}

void browser_tabs_rename_group(BrowserTabGroup *group, const char *name)
{
    while (*name == ' ')
        ++name;
    size_t length = strlen(name);
    while (length && name[length - 1] == ' ')
        --length;
    if (length && length <= BROWSER_GROUP_NAME_MAX) {
        memcpy(group->name, name, length);
        group->name[length] = '\0';
    }
    group->tabs->list_dirty = true;
}

void browser_tabs_toggle_group(BrowserTabGroup *group)
{
    group->collapsed = !group->collapsed;
    group->tabs->list_dirty = true;
    ca_instance_wake();
}

void browser_tabs_ungroup(BrowserTabGroup *group)
{
    group->removing = true;
    ca_instance_wake();
}

/** Deletes a group while keeping all its tabs. */
static void remove_group(BrowserTabs *tabs, BrowserTabGroup *group)
{
    BrowserTabGroup **link = &tabs->groups;
    while (*link != group)
        link = &(*link)->next;
    *link = group->next;
    for (BrowserTab *tab = tabs->first; tab; tab = tab->next) {
        if (tab->group == group)
            tab->group = NULL;
    }
    for (BrowserTabRequest *request = tabs->requests; request; request = request->next) {
        if (request->group == group)
            request->group = NULL;
    }
    free(group);
    tabs->list_dirty = true;
}

/** Recreates saved groups and tabs, leaving each page unloaded until it is selected. */
static void restore_session(BrowserTabs *tabs, const BrowserSession *session, bool select)
{
    BrowserTabGroup **groups = session->group_count
        ? calloc(session->group_count, sizeof(*groups)) : NULL;
    for (size_t i = 0; groups && i < session->group_count; ++i) {
        groups[i] = create_group(tabs, session->groups[i].name, strlen(session->groups[i].name));
        if (groups[i])
            groups[i]->collapsed = session->groups[i].collapsed;
    }
    BrowserTab *active = NULL;
    for (size_t i = 0; i < session->tab_count; ++i) {
        const BrowserSessionTab *saved = &session->tabs[i];
        bool start = strcmp(saved->url, BROWSER_START_URL) == 0;
        if (!start && !tabs->allow_navigation(NULL, saved->url, tabs->data))
            continue;
        BrowserTabRequest request = {
            .group = groups && saved->group >= 0 ? groups[saved->group] : NULL,
            .url = saved->url,
            .title = saved->title,
            .state = saved->state,
            .state_size = saved->state_size,
            .zoom = saved->zoom,
            .deferred = !start,
        };
        BrowserTab *tab = add_tab(tabs, &request);
        if (tab && (!active || i <= session->active))
            active = tab;
    }
    free(groups);
    if (select && active)
        select_tab(tabs, active);
}

void browser_tabs_build_pages(BrowserTabs *tabs)
{
    tabs->pages = ca_div_begin(&(Ca_DivDesc){
        .direction = CA_VERTICAL, .style = "page-pages", .clip_content = true,
    });
    ca_div_end();
}

void browser_tabs_open_session(BrowserTabs *tabs, const BrowserSession *session,
                               const char *initial_url)
{
    if (tabs->supported) {
        restore_session(tabs, session, !initial_url);
        if (initial_url || !tabs->active) {
            BrowserTabRequest initial = {
                .url = (char *)initial_url, .zoom = BROWSER_DEFAULT_ZOOM, .select = true,
            };
            add_tab(tabs, &initial);
        }
    }
}

BrowserTab *browser_tabs_find(const BrowserTabs *tabs, const char *key)
{
    BrowserTab *tab = tabs->first;
    while (tab && strcmp(tab->key, key) != 0)
        tab = tab->next;
    return tab;
}

/** Saves the page history of a restorable tab alongside its session record. */
static void snapshot_state(const BrowserTab *tab, BrowserSession *session)
{
    if (tab->unloaded) {
        browser_session_set_state(session, tab->state, tab->state_size);
        return;
    }
    size_t size = ca_webview_save_state(tab->view, NULL, 0);
    unsigned char *state = size && size <= BROWSER_PAGE_STATE_MAX ? malloc(size) : NULL;
    if (state && ca_webview_save_state(tab->view, state, size) == size)
        browser_session_set_state(session, state, size);
    free(state);
}

void browser_tab_reload(BrowserTab *tab)
{
    if (!*ca_webview_url(tab->view) && tab->url)
        ca_webview_load_url(tab->view, tab->url);
    else
        ca_webview_reload(tab->view);
}

bool browser_tabs_snapshot(const BrowserTabs *tabs, BrowserSession *session)
{
    for (const BrowserTabGroup *group = tabs->groups; group; group = group->next) {
        if (!browser_session_add_group(session, group->name, group->collapsed))
            return false;
    }
    for (const BrowserTab *tab = tabs->first; tab; tab = tab->next) {
        const char *url = tab->start ? BROWSER_START_URL : browser_tab_url(tab);
        bool restorable = tab->start ||
            (strcmp(url, BROWSER_START_URL) != 0 &&
             tabs->allow_navigation(NULL, url, tabs->data) && strncmp(url, "blob:", 5) != 0);
        if (!restorable)
            continue;
        int index = -1, position = 0;
        for (const BrowserTabGroup *group = tabs->groups; group; group = group->next, ++position) {
            if (tab->group == group)
                index = position;
        }
        if (tab == tabs->active)
            session->active = session->tab_count;
        if (!browser_session_add_tab(session, url, tab->title, index, (unsigned)tab->zoom))
            return false;
        if (!tab->start)
            snapshot_state(tab, session);
    }
    return true;
}

void browser_tabs_tick(BrowserTabs *tabs)
{
    while (tabs->requests) {
        BrowserTabRequest *request = tabs->requests;
        tabs->requests = request->next;
        add_tab(tabs, request);
        free_request(request);
    }
    for (BrowserTab *tab = tabs->first; tab; tab = tab->next) {
        if (tab->requested) {
            tab->requested = false;
            select_tab(tabs, tab);
        }
    }
    for (BrowserTab *tab = tabs->first, *next; tab; tab = next) {
        next = tab->next;
        if (tab->closing) {
            tab->closing = false;
            close_tab(tabs, tab);
        }
    }
    for (BrowserTabGroup *group = tabs->groups, *next; group; group = next) {
        next = group->next;
        if (group->removing)
            remove_group(tabs, group);
    }
}

void browser_tabs_cancel_requests(BrowserTabs *tabs)
{
    while (tabs->requests) {
        BrowserTabRequest *request = tabs->requests;
        tabs->requests = request->next;
        free_request(request);
    }
}

void browser_tabs_destroy(BrowserTabs *tabs)
{
    while (tabs->first) {
        BrowserTab *tab = tabs->first;
        tabs->first = tab->next;
        free_tab(tab);
    }
    while (tabs->groups) {
        BrowserTabGroup *group = tabs->groups;
        tabs->groups = group->next;
        free(group);
    }
    while (tabs->closed_count)
        free(tabs->closed[--tabs->closed_count]);
}
