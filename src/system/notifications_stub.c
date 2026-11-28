#include "notifications.h"

void browser_notifications_start(BrowserNotificationFn activated,
                                 BrowserNotificationErrorFn failed, void *data)
{
    (void)activated;
    (void)failed;
    (void)data;
}

void browser_notifications_show(const char *token, const char *title, const char *site,
                                const char *body)
{
    (void)token;
    (void)title;
    (void)site;
    (void)body;
}

void browser_notifications_stop(void)
{
}
