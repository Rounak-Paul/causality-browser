#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include "credentials.h"

/* Marks the keychain items this browser owns, so they can be found and removed together. */
static NSString *const kItemDescription = @"Causality Browser password";
static NSString *const kServicePrefix = @"com.causality.browser:";

/** Returns the query selecting this browser's items, optionally for one site. */
static NSMutableDictionary *item_query(NSString *origin)
{
    NSMutableDictionary *query = [@{
        (__bridge id)kSecClass: (__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrDescription: kItemDescription,
    } mutableCopy];
    if (origin)
        query[(__bridge id)kSecAttrService] = [kServicePrefix stringByAppendingString:origin];
    return query;
}

bool browser_credentials_supported(void)
{
    return true;
}

bool browser_credentials_find(const char *origin, const char *username, BrowserCredential *found)
{
    @autoreleasepool {
        NSString *site = [NSString stringWithUTF8String:origin];
        NSString *wanted = [NSString stringWithUTF8String:username];
        if (!site || !wanted) return false;

        NSMutableDictionary *query = item_query(site);
        query[(__bridge id)kSecReturnAttributes] = @YES;
        query[(__bridge id)kSecMatchLimit] = (__bridge id)kSecMatchLimitAll;
        if (wanted.length) query[(__bridge id)kSecAttrAccount] = wanted;
        CFTypeRef result = NULL;
        if (SecItemCopyMatching((__bridge CFDictionaryRef)query, &result) != errSecSuccess)
            return false;
        NSArray<NSDictionary *> *items = CFBridgingRelease(result);
        NSDictionary *newest = nil;
        for (NSDictionary *item in items) {
            NSDate *date = item[(__bridge id)kSecAttrModificationDate];
            if (!newest || [date compare:newest[(__bridge id)kSecAttrModificationDate]] ==
                               NSOrderedDescending)
                newest = item;
        }
        NSString *account = newest[(__bridge id)kSecAttrAccount];
        if (!account) return false;

        NSMutableDictionary *secret = item_query(site);
        secret[(__bridge id)kSecAttrAccount] = account;
        secret[(__bridge id)kSecReturnData] = @YES;
        CFTypeRef data = NULL;
        if (SecItemCopyMatching((__bridge CFDictionaryRef)secret, &data) != errSecSuccess)
            return false;
        NSData *bytes = CFBridgingRelease(data);
        if (bytes.length >= sizeof(found->password) ||
            ![account getCString:found->username maxLength:sizeof(found->username)
                        encoding:NSUTF8StringEncoding])
            return false;
        memcpy(found->password, bytes.bytes, bytes.length);
        found->password[bytes.length] = '\0';
        return true;
    }
}

bool browser_credentials_save(const char *origin, const BrowserCredential *credential)
{
    @autoreleasepool {
        NSString *site = [NSString stringWithUTF8String:origin];
        NSString *account = [NSString stringWithUTF8String:credential->username];
        NSData *secret = [NSData dataWithBytes:credential->password
                                        length:strlen(credential->password)];
        if (!site || !account) return false;

        NSMutableDictionary *query = item_query(site);
        query[(__bridge id)kSecAttrAccount] = account;
        NSDictionary *update = @{(__bridge id)kSecValueData: secret};
        OSStatus status = SecItemUpdate((__bridge CFDictionaryRef)query,
                                        (__bridge CFDictionaryRef)update);
        if (status == errSecItemNotFound) {
            query[(__bridge id)kSecValueData] = secret;
            query[(__bridge id)kSecAttrLabel] =
                [NSString stringWithFormat:@"Causality Browser (%@)", site];
            status = SecItemAdd((__bridge CFDictionaryRef)query, NULL);
        }
        return status == errSecSuccess;
    }
}

bool browser_credentials_clear(void)
{
    @autoreleasepool {
        CFDictionaryRef query = (__bridge CFDictionaryRef)item_query(nil);
        OSStatus status;
        /* The file keychain may remove only one matching item per call. */
        do status = SecItemDelete(query);
        while (status == errSecSuccess);
        return status == errSecItemNotFound;
    }
}
