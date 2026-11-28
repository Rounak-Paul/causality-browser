#pragma once

#include <stdbool.h>

/** Receives, on the UI thread, the token of a notification the user activated. */
typedef void (*BrowserNotificationFn)(const char *token, void *data);

/** Receives, on the UI thread, why a notification could not be shown. */
typedef void (*BrowserNotificationErrorFn)(const char *message, void *data);

/** Starts delivering system notification activations to the callbacks. */
void browser_notifications_start(BrowserNotificationFn activated,
                                 BrowserNotificationErrorFn failed, void *data);

/**
 * Posts a system notification, asking the user to allow the application's notifications the
 * first time. token is returned on activation and replaces an earlier one with the same value.
 */
void browser_notifications_show(const char *token, const char *title, const char *site,
                                const char *body);

/** Stops delivering callbacks. */
void browser_notifications_stop(void);
