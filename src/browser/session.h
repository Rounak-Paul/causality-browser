#pragma once

#include <stdbool.h>
#include <stddef.h>

enum {
    BROWSER_GROUP_NAME_MAX = 64,
    /* Larger page histories are not saved; the tab still restores its address. */
    BROWSER_PAGE_STATE_MAX = 512 * 1024,
};

/** One saved tab group. */
typedef struct BrowserSessionGroup {
    char name[BROWSER_GROUP_NAME_MAX + 1];
    bool collapsed;
} BrowserSessionGroup;

/** One saved tab. group indexes the session's groups, or is -1 when ungrouped. */
typedef struct BrowserSessionTab {
    char *url;
    char *title;
    unsigned char *state;
    size_t state_size;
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

/** Copies serialized page history onto the most recently added tab. */
bool browser_session_set_state(BrowserSession *session, const void *state, size_t size);

/**
 * Reads the saved session into an empty session. Damaged records are skipped. Returns false
 * when there is no readable session of a known format.
 */
bool browser_session_load(BrowserSession *session);

/** Atomically replaces the saved session. */
bool browser_session_save(const BrowserSession *session);

/** Releases a session's records and resets it to empty. */
void browser_session_free(BrowserSession *session);
