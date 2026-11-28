#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "data_path.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#else
#include <sys/stat.h>
#endif

enum { DATA_PATH_MAX = 4096 };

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
    char directory[DATA_PATH_MAX];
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

char *browser_data_read(const char *name, size_t maximum)
{
    char path[DATA_PATH_MAX];
    if (!browser_data_path(name, path, sizeof(path)))
        return NULL;
    FILE *file = fopen(path, "rb");
    if (!file)
        return NULL;
    long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    char *text = size > 0 && (size_t)size <= maximum && fseek(file, 0, SEEK_SET) == 0
        ? malloc((size_t)size + 1) : NULL;
    if (text && fread(text, 1, (size_t)size, file) != (size_t)size) {
        free(text);
        text = NULL;
    }
    fclose(file);
    if (text)
        text[size] = '\0';
    return text;
}

bool browser_data_write(const char *name, BrowserDataWriteFn write, const void *data)
{
    char path[DATA_PATH_MAX];
    char temporary[DATA_PATH_MAX];
    if (!browser_data_path(name, path, sizeof(path)))
        return false;
    int count = snprintf(temporary, sizeof(temporary), "%s.new", path);
    if (count < 0 || (size_t)count >= sizeof(temporary))
        return false;
    FILE *file = fopen(temporary, "wb");
    if (!file)
        return false;
    bool written = true;
#ifndef _WIN32
    written = fchmod(fileno(file), S_IRUSR | S_IWUSR) == 0;
#endif
    written = written && write(file, data) && !ferror(file);
    written = fclose(file) == 0 && written;
#ifdef _WIN32
    written = written && MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING);
#else
    written = written && rename(temporary, path) == 0;
#endif
    if (!written)
        remove(temporary);
    return written;
}

char *browser_data_field(char **cursor)
{
    char *field = *cursor;
    if (!field)
        return NULL;
    char *end = strchr(field, '\t');
    if (end)
        *end++ = '\0';
    *cursor = end;
    return field;
}

void browser_data_put_field(FILE *file, const char *text)
{
    for (const unsigned char *byte = (const unsigned char *)text; *byte; ++byte)
        fputc(*byte < ' ' ? ' ' : *byte, file);
}
