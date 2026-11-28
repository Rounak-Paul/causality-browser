#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "data_path.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

/** Creates one directory readable only by the user, accepting one that already exists. */
static bool make_directory(const char *path)
{
#ifdef _WIN32
    return _mkdir(path) == 0 || errno == EEXIST;
#else
    return mkdir(path, 0700) == 0 || errno == EEXIST;
#endif
}

/** Creates every missing directory along path, which is restored before returning. */
static bool make_directories(char *path)
{
    for (char *cursor = path + 1; *cursor; ++cursor) {
        if (*cursor != '/')
            continue;
        *cursor = '\0';
        bool made = make_directory(path);
        *cursor = '/';
        if (!made && cursor[-1] != ':')
            return false;
    }
    return make_directory(path);
}

bool browser_data_path(const char *name, char *path, size_t capacity)
{
    char directory[4096];
#if defined(_WIN32)
    const char *base = getenv("LOCALAPPDATA");
    const char *suffix = "/Causality Browser";
#elif defined(__APPLE__)
    const char *base = getenv("HOME");
    const char *suffix = "/Library/Application Support/com.causality.browser";
#else
    const char *base = getenv("XDG_STATE_HOME");
    const char *suffix = "/causality-browser";
    if (!base || base[0] != '/') {
        base = getenv("HOME");
        suffix = "/.local/state/causality-browser";
    }
#endif
    if (!base || !*base)
        return false;
    int count = snprintf(directory, sizeof(directory), "%s%s", base, suffix);
    if (count < 0 || (size_t)count >= sizeof(directory) || !make_directories(directory))
        return false;
    count = snprintf(path, capacity, "%s/%s", directory, name);
    return count >= 0 && (size_t)count < capacity;
}
