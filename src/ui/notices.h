#pragma once

#include <causality.h>

/** A short message floating at the bottom of the page that dismisses itself. */
typedef struct BrowserNotices {
    Ca_Window *window;
    Ca_Div *row;
    Ca_Label *text;
    double deadline;
} BrowserNotices;

/** Builds the hidden message into the active container. window must be set. */
void browser_notices_build(BrowserNotices *notices);

/** Shows message for a few seconds; an empty message hides the current one. */
void browser_notices_show(BrowserNotices *notices, const char *message);

/** Hides an expired message. Call once per frame. */
void browser_notices_tick(BrowserNotices *notices, double now);
