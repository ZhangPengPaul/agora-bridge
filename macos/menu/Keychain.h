#pragma once
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#include "config.hpp"

// The macOS app stores only its own RTC token. Profile files are private
// import artifacts, not dependencies of the installed application.
class KeychainVault final : public TokenVault {
    static NSMutableDictionary *query(const std::string &key) {
        NSString *account = [NSString stringWithUTF8String:key.c_str()];
        return [@{(id)kSecClass: (id)kSecClassGenericPassword,
                  (id)kSecAttrService: @"local.agora-anywhere.AgoraBridge.RTC",
                  (id)kSecAttrAccount: account} mutableCopy];
    }
  public:
    std::string add(const std::string &token) override {
        std::string key = NSUUID.UUID.UUIDString.UTF8String;
        auto item = query(key);
        item[(id)kSecValueData] = [NSData dataWithBytes:token.data() length:token.size()];
        if (SecItemAdd((__bridge CFDictionaryRef)item, nullptr) != errSecSuccess)
            throw std::runtime_error("Cannot save the RTC token to Keychain");
        return key;
    }
    std::string read(const std::string &key) override {
        auto item = query(key);
        item[(id)kSecReturnData] = @YES;
        item[(id)kSecMatchLimit] = (id)kSecMatchLimitOne;
        CFTypeRef result = nullptr;
        auto rc = SecItemCopyMatching((__bridge CFDictionaryRef)item, &result);
        NSData *data = CFBridgingRelease(result);
        if (rc != errSecSuccess || !data.length)
            throw std::runtime_error("Cannot read the RTC token from Keychain");
        return std::string(static_cast<const char *>(data.bytes),data.length);
    }
    void remove(const std::string &key) override {
        SecItemDelete((__bridge CFDictionaryRef)query(key));
    }
};
