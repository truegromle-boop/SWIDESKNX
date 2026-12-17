#pragma once

// Console serial-number (PRODINFO/cal0) status classification.
// A blanked PRODINFO (Atmosphère blank_prodinfo or Incognito) reports either
// an empty string, all-zeroes, or the placeholder "XAW00000000000".

#include <cstdint>
#include <string>

namespace desknx::serial {

enum class Status : uint8_t { Unknown, Ok, Blanked, Invalid };

struct Result {
    Status status = Status::Unknown;
    // Masked serial for Ok ("XAW…452"), placeholder for Blanked, sanitized raw
    // value for Invalid. Never the full serial number.
    std::string display;
};

inline Result classify(const std::string &raw) {
    Result out;
    std::string s;
    for (unsigned char c : raw) {
        if (c == 0) break;
        if (c >= 0x20 && c < 0x7f) s.push_back(static_cast<char>(c));
    }
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    if (s.empty()) {
        out.status = Status::Blanked;
        return out;
    }
    std::string up = s;
    for (char &c : up) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    std::string compact;
    for (char c : up) {
        if (c == ' ' || c == '-' || c == '_') continue;
        compact.push_back(c);
    }
    if (compact.empty()) {
        out.status = Status::Blanked;
        return out;
    }
    bool allDigitsZero = true;
    bool sawDigit = false;
    bool allCharsZeroX = true;
    for (char c : compact) {
        const bool digit = c >= '0' && c <= '9';
        if (digit) {
            sawDigit = true;
            if (c != '0') allDigitsZero = false;
        }
        if (!(c == '0' || c == 'X')) allCharsZeroX = false;
    }
    // "00000000000000", "XAW00000000000", "XXXX", "XAW000000000000" etc.
    const bool prefixPlaceholder =
        (compact[0] == 'X' && compact.size() >= 4 && compact[1] >= 'A' && compact[1] <= 'Z' && compact[2] >= 'A' &&
         compact[2] <= 'Z' && allDigitsZero && sawDigit);
    if (allCharsZeroX || (sawDigit && allDigitsZero) || prefixPlaceholder) {
        out.status = Status::Blanked;
        out.display = compact;
        return out;
    }
    // Standard console serial: three letters + eleven digits (last is check digit).
    bool formatOk = compact.size() == 14;
    if (formatOk) {
        for (int i = 0; i < 3; ++i) {
            if (compact[static_cast<size_t>(i)] < 'A' || compact[static_cast<size_t>(i)] > 'Z') formatOk = false;
        }
        for (int i = 3; i < 14; ++i) {
            if (compact[static_cast<size_t>(i)] < '0' || compact[static_cast<size_t>(i)] > '9') formatOk = false;
        }
    }
    if (!formatOk) {
        out.status = Status::Invalid;
        out.display = s.size() > 20 ? s.substr(0, 20) : s;
        return out;
    }
    int odd = 0, even = 0;
    for (int i = 0; i < 10; ++i) {
        const int d = compact[static_cast<size_t>(3 + i)] - '0';
        if ((i % 2) == 0) odd += d;
        else even += d;
    }
    const int calc = (10 - ((odd + 3 * even) % 10)) % 10;
    if (calc != compact[13] - '0') {
        out.status = Status::Invalid;
        out.display = s.size() > 20 ? s.substr(0, 20) : s;
        return out;
    }
    out.status = Status::Ok;
    out.display = compact.substr(0, 3) + "\xE2\x80\xA6" + compact.substr(11, 3);
    return out;
}

} // namespace desknx::serial
