#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/**
 * Writes the path of a file in the browser's private per-user data directory to path, which has
 * capacity bytes, creating the directory. Returns false when no such directory is available.
 */
bool browser_data_path(const char *name, char *path, size_t capacity);

/**
 * Reads a data file of at most maximum bytes into a NUL-terminated buffer the caller frees.
 * Returns NULL when the file is missing, empty, too large, or unreadable.
 */
char *browser_data_read(const char *name, size_t maximum);

/** Writes a data file's contents to file, returning false on failure. */
typedef bool (*BrowserDataWriteFn)(FILE *file, const void *data);

/** Atomically replaces a data file, readable only by the user, with what write produces. */
bool browser_data_write(const char *name, BrowserDataWriteFn write, const void *data);

/** Splits the next tab-separated field from *cursor, returning NULL when none remain. */
char *browser_data_field(char **cursor);

/** Writes text as one field, replacing the control characters that delimit records. */
void browser_data_put_field(FILE *file, const char *text);
