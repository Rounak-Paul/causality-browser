#import <AppKit/AppKit.h>

#include "external_url.h"

bool browser_external_url_open(const char *url)
{
    @autoreleasepool {
        NSString *text = url ? [NSString stringWithUTF8String:url] : nil;
        NSURL *target = text ? [NSURL URLWithString:text] : nil;
        NSString *scheme = target.scheme.lowercaseString;
        if (!scheme || ![@[@"mailto", @"tel", @"facetime", @"facetime-audio"] containsObject:scheme])
            return false;
        return [[NSWorkspace sharedWorkspace] openURL:target];
    }
}
