#pragma once

#include <stdbool.h>

/**
 * Hands a mail, telephone or FaceTime link to the system's default application.
 * Returns false for any other scheme or when no application accepts url.
 */
bool browser_external_url_open(const char *url);
