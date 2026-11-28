#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * Writes the path of a file in the browser's private per-user data directory to path, which has
 * capacity bytes, creating the directory. Returns false when no such directory is available.
 */
bool browser_data_path(const char *name, char *path, size_t capacity);
