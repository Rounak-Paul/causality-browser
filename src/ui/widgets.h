#pragma once

#include <causality.h>
#include <stddef.h>

/** Adds a leaf button with an optional tooltip to the active container. */
Ca_Button *browser_button(const char *text, const char *style, const char *hint,
                          Ca_ClickFn click, void *data);

/** Copies as much of text as fits without splitting a UTF-8 sequence. */
void browser_copy_label(char *label, size_t capacity, const char *text);

/** Writes an address without its scheme, a leading "www." or a lone trailing slash. */
void browser_display_address(const char *url, char *output, size_t capacity);
