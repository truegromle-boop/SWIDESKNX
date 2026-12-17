#pragma once

// Lock-screen gesture password helpers.
//
// The password is a 4..8 press sequence on the D-pad, stored only as a salted
// SHA-256 hex digest in the DeskNX config (never as plain presses). Pure and
// header-only so both the Switch backend and host tests can verify it.

#include "update_util.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace desknx::lock {

constexpr size_t MinPresses = 4;
constexpr size_t MaxPresses = 8;

inline bool isHex(const std::string &s) {
    if (s.empty()) return false;
    for (char c : s) {
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        const bool upper = c >= 'A' && c <= 'F';
        if (!digit && !lower && !upper) return false;
    }
    return true;
}

inline std::string lowerHex(std::string s) {
    for (char &c : s) {
        if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

inline bool isPatternChar(char c) { return c == 'U' || c == 'D' || c == 'L' || c == 'R'; }

inline bool validPatternShape(const std::string &pattern) {
    if (pattern.size() < MinPresses || pattern.size() > MaxPresses) return false;
    for (char c : pattern) {
        if (!isPatternChar(c)) return false;
    }
    return true;
}

inline std::string hashPattern(const std::string &salt, const std::string &pattern) {
    const std::string input = salt + ":desknx-lock:" + pattern;
    char hex[65];
    desknx::update::sha256Hex(input.data(), input.size(), hex);
    return std::string(hex);
}

inline std::string makeSalt(uint64_t seedA, uint64_t seedB) {
    char input[128];
    std::snprintf(input, sizeof(input), "desknx-lock-salt:%016llx:%016llx",
                  static_cast<unsigned long long>(seedA), static_cast<unsigned long long>(seedB));
    char hex[65];
    desknx::update::sha256Hex(input, std::char_traits<char>::length(input), hex);
    return std::string(hex, 32); // 16 bytes / 128 bits of salt
}

inline bool credentialValid(const std::string &salt, const std::string &hash, size_t length) {
    if (length < MinPresses || length > MaxPresses) return false;
    if (salt.size() < 16 || salt.size() > 64 || !isHex(salt)) return false;
    if (hash.size() != 64 || !isHex(hash)) return false;
    return true;
}

inline bool verify(const std::string &salt, const std::string &hash, size_t length,
                   const std::string &pattern) {
    if (!credentialValid(salt, hash, length)) return false;
    if (!validPatternShape(pattern) || pattern.size() != length) return false;
    return hashPattern(salt, pattern) == lowerHex(hash);
}

} // namespace desknx::lock
