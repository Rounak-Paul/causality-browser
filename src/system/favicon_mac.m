#import <AppKit/AppKit.h>

#include "favicon.h"

static const NSUInteger kIconBytesMax = 512 * 1024;

/* Advances on cancel so that results already on their way are ignored. */
static NSUInteger generation;
static NSURLSession *session;

/** Draws an image into the fixed icon size and returns straight-alpha RGBA, or nil. */
static NSData *scaled_pixels(NSData *encoded)
{
    NSImage *image = [[NSImage alloc] initWithData:encoded];
    if (!image) return nil;
    const size_t side = BROWSER_FAVICON_SIZE;
    NSMutableData *pixels = [NSMutableData dataWithLength:side * side * 4];
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(pixels.mutableBytes, side, side, 8, side * 4,
        space, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    if (!context) return nil;

    NSRect target = NSMakeRect(0, 0, side, side);
    CGImageRef bitmap = [image CGImageForProposedRect:&target context:nil hints:nil];
    if (bitmap) CGContextDrawImage(context, CGRectMake(0, 0, side, side), bitmap);
    CGContextRelease(context);
    if (!bitmap) return nil;

    uint8_t *pixel = pixels.mutableBytes;
    for (size_t i = 0; i < side * side; ++i, pixel += 4) {
        if (!pixel[3]) continue;
        for (size_t channel = 0; channel < 3; ++channel)
            pixel[channel] = (uint8_t)MIN(255, pixel[channel] * 255 / pixel[3]);
    }
    return pixels;
}

void browser_favicon_fetch(const char *host, const char *url, BrowserFaviconFn done, void *data)
{
    @autoreleasepool {
        NSString *name = [NSString stringWithUTF8String:host];
        NSString *text = [NSString stringWithUTF8String:url];
        NSURL *target = text ? [NSURL URLWithString:text] : nil;
        NSString *scheme = target.scheme.lowercaseString;
        if (!name || !scheme || ![@[@"http", @"https", @"data"] containsObject:scheme]) {
            done(host, NULL, data);
            return;
        }
        if (!session) {
            NSURLSessionConfiguration *configuration =
                NSURLSessionConfiguration.ephemeralSessionConfiguration;
            configuration.HTTPShouldSetCookies = NO;
            configuration.timeoutIntervalForResource = 20;
            session = [NSURLSession sessionWithConfiguration:configuration];
        }
        NSUInteger started = generation;
        [[session dataTaskWithURL:target completionHandler:^(NSData *body, NSURLResponse *response,
                                                             NSError *error) {
            BOOL ok = !error && body.length && body.length <= kIconBytesMax &&
                (![response isKindOfClass:NSHTTPURLResponse.class] ||
                 ((NSHTTPURLResponse *)response).statusCode == 200);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (started != generation) return;
                NSData *pixels = ok ? scaled_pixels(body) : nil;
                done(name.UTF8String, pixels.bytes, data);
            });
        }] resume];
    }
}

void browser_favicon_cancel(void)
{
    ++generation;
    [session invalidateAndCancel];
    session = nil;
}
