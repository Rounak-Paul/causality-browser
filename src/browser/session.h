#pragma once

#include <stdbool.h>
#include <stddef.h>

enum { BROWSER_GROUP_NAME_MAX = 64 };

/** One saved tab group. */
typedef struct BrowserSessionGroup {
    char name[BROWSER_GROUP_NAME_MAX + 1];
    bool collapsed;
} BrowserSessionGroup;

/** One saved tab. group indexes the session's groups, or is -1 when ungrouped. */
typedef struct BrowserSessionTab {
    char *url;
    char *title;
    int group;
    unsigned zoom;
} BrowserSessionTab;

/** The window, rail, and tab state carried between launches. */
typedef struct BrowserSession {
    BrowserSessionGroup *groups;
    BrowserSessionTab *tabs;
    size_t group_count;
    size_t tab_count;
    size_t active;
    int x, y, width, height;
    bool has_window;
    bool expanded;
} BrowserSession;

/** Appends a group, returning false when out of memory. */
bool browser_session_add_group(BrowserSession *session, const char *name, bool collapsed);

/** Appends a copy of a tab, returning false when out of memory. title may be NULL. */
bool browser_session_add_tab(BrowserSession *session, const char *url, const char *title,
                             int group, unsigned zoom);

/**
 * Reads the saved session into an empty session. Damaged records are skipped. Returns false
 * when there is no readable session of a known format.
 */
bool browser_session_load(BrowserSession *session);

/** Atomically replaces the saved session. */
bool browser_session_save(const BrowserSession *session);

/** Releases a session's records and resets it to empty. */
void browser_session_free(BrowserSession *session);
