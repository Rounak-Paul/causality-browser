#import <AppKit/AppKit.h>
#import <UserNotifications/UserNotifications.h>

#include "notifications.h"

/** Routes notification center events to the browser's callbacks. */
@interface BrowserNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@property(nonatomic) BrowserNotificationFn activated;
@property(nonatomic) BrowserNotificationErrorFn failed;
@property(nonatomic) void *data;
- (void)report:(NSString *)message;
@end

@implementation BrowserNotificationDelegate

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completion
{
    if (@available(macOS 11.0, *))
        completion(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionSound);
    else
        completion(UNNotificationPresentationOptionAlert | UNNotificationPresentationOptionSound);
}

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
didReceiveNotificationResponse:(UNNotificationResponse *)response
         withCompletionHandler:(void (^)(void))completion
{
    NSString *token = response.notification.request.identifier;
    BOOL opened = [response.actionIdentifier
        isEqualToString:UNNotificationDefaultActionIdentifier];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (opened && self.activated) {
            [NSApp activateIgnoringOtherApps:YES];
            self.activated(token.UTF8String, self.data);
        }
    });
    completion();
}

- (void)report:(NSString *)message
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if (self.failed) self.failed(message.UTF8String, self.data);
    });
}

@end

static BrowserNotificationDelegate *delegate;

/** Returns the notification center, which exists only for bundled applications. */
static UNUserNotificationCenter *center(void)
{
    return NSBundle.mainBundle.bundleIdentifier
        ? UNUserNotificationCenter.currentNotificationCenter : nil;
}

void browser_notifications_start(BrowserNotificationFn activated,
                                 BrowserNotificationErrorFn failed, void *data)
{
    delegate = [BrowserNotificationDelegate new];
    delegate.activated = activated;
    delegate.failed = failed;
    delegate.data = data;
    center().delegate = delegate;
}

void browser_notifications_show(const char *token, const char *title, const char *site,
                                const char *body)
{
    @autoreleasepool {
        UNUserNotificationCenter *notifications = center();
        BrowserNotificationDelegate *owner = delegate;
        NSString *identifier = [NSString stringWithUTF8String:token];
        if (!notifications || !owner || !identifier) return;
        UNMutableNotificationContent *content = [UNMutableNotificationContent new];
        content.title = [NSString stringWithUTF8String:title] ?: @"";
        content.subtitle = [NSString stringWithUTF8String:site] ?: @"";
        content.body = [NSString stringWithUTF8String:body] ?: @"";
        content.sound = UNNotificationSound.defaultSound;
        UNNotificationRequest *request =
            [UNNotificationRequest requestWithIdentifier:identifier content:content trigger:nil];
        [notifications requestAuthorizationWithOptions:UNAuthorizationOptionAlert |
                                                       UNAuthorizationOptionSound
                                     completionHandler:^(BOOL granted, NSError *error) {
            if (!granted) {
                [owner report:@"Allow Causality Browser notifications in System Settings."];
                return;
            }
            [notifications addNotificationRequest:request withCompletionHandler:^(NSError *failure) {
                if (failure) [owner report:failure.localizedDescription];
            }];
        }];
    }
}

void browser_notifications_stop(void)
{
    center().delegate = nil;
    delegate.activated = NULL;
    delegate.failed = NULL;
    delegate = nil;
}
