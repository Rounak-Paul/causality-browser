#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>

#include "web_platform.h"

#include <sys/stat.h>

static const NSTimeInterval kCookieTimeout = 3.0;
static const CGFloat kReachableTitle = 80.0;

bool browser_web_application_name(const char *version, char *output, size_t capacity)
{
    @autoreleasepool {
        NSURL *safari = [[NSWorkspace sharedWorkspace]
            URLForApplicationWithBundleIdentifier:@"com.apple.Safari"];
        NSString *engine = safari ? [NSBundle bundleWithURL:safari]
            .infoDictionary[@"CFBundleShortVersionString"] : nil;
        if (!engine.length) return false;
        int count = snprintf(output, capacity, "Version/%s Safari/605.1.15 CausalityBrowser/%s",
                             engine.UTF8String, version);
        return count >= 0 && (size_t)count < capacity;
    }
}

bool browser_screen_shows(int x, int y, int width)
{
    @autoreleasepool {
        NSArray<NSScreen *> *screens = NSScreen.screens;
        if (!screens.count) return false;
        /* Window coordinates grow downward from the primary screen's top edge. */
        NSRect title = NSMakeRect(x, NSMaxY(screens.firstObject.frame) - y - 1, width, 1);
        for (NSScreen *screen in screens) {
            if (NSWidth(NSIntersectionRect(title, screen.visibleFrame)) >= kReachableTitle)
                return true;
        }
        return false;
    }
}

/** Runs the main run loop until finished reports true or the cookie timeout passes. */
static void wait_for(BOOL (^finished)(void))
{
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:kCookieTimeout];
    while (!finished() && deadline.timeIntervalSinceNow > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
}

void browser_session_cookies_restore(const char *path)
{
    @autoreleasepool {
        NSData *data = [NSData dataWithContentsOfFile:@(path)];
        id saved = data ? [NSPropertyListSerialization propertyListWithData:data options:0
                                                                    format:NULL error:nil] : nil;
        if (![saved isKindOfClass:NSArray.class]) return;
        WKHTTPCookieStore *store = WKWebsiteDataStore.defaultDataStore.httpCookieStore;
        __block NSUInteger pending = 0;
        for (id properties in (NSArray *)saved) {
            if (![properties isKindOfClass:NSDictionary.class]) continue;
            NSHTTPCookie *cookie = [NSHTTPCookie cookieWithProperties:properties];
            if (!cookie) continue;
            ++pending;
            [store setCookie:cookie completionHandler:^{ --pending; }];
        }
        wait_for(^BOOL { return pending == 0; });
    }
}

/** Returns a cookie's properties in property list form, keeping its script protection. */
static NSDictionary *cookie_record(NSHTTPCookie *cookie)
{
    NSMutableDictionary *record = [NSMutableDictionary dictionary];
    [cookie.properties enumerateKeysAndObjectsUsingBlock:^(NSHTTPCookiePropertyKey key, id value,
                                                           BOOL *stop) {
        if ([value isKindOfClass:NSURL.class]) record[key] = ((NSURL *)value).absoluteString;
        else if ([value isKindOfClass:NSString.class] || [value isKindOfClass:NSNumber.class] ||
                 [value isKindOfClass:NSDate.class]) record[key] = value;
    }];
    if (cookie.HTTPOnly) record[@"HttpOnly"] = @"TRUE";
    return record;
}

void browser_session_cookies_save(const char *path, bool wait)
{
    @autoreleasepool {
        NSString *destination = @(path);
        __block BOOL finished = NO;
        [WKWebsiteDataStore.defaultDataStore.httpCookieStore
            getAllCookies:^(NSArray<NSHTTPCookie *> *cookies) {
                NSMutableArray *records = [NSMutableArray array];
                for (NSHTTPCookie *cookie in cookies) {
                    if (cookie.sessionOnly) [records addObject:cookie_record(cookie)];
                }
                NSData *data = [NSPropertyListSerialization
                    dataWithPropertyList:records format:NSPropertyListBinaryFormat_v1_0
                                 options:0 error:nil];
                if ([data writeToFile:destination options:NSDataWritingAtomic error:nil])
                    chmod(destination.fileSystemRepresentation, S_IRUSR | S_IWUSR);
                else
                    NSLog(@"Could not save session cookies.");
                finished = YES;
            }];
        if (wait) wait_for(^BOOL { return finished; });
    }
}
