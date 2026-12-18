#pragma once

// Pure retry policy helpers for the GitHub updater. Host-compatible: no libcurl
// dependency, the curl error codes below are mirrored numerically and checked
// with static_assert in github_updater.cpp.

#include <cstddef>
#include <cstdint>

namespace desknx::update {

constexpr int kCurlCouldntResolveHost = 6;
constexpr int kCurlCouldntConnect = 7;
constexpr int kCurlPartialFile = 18;
constexpr int kCurlTimeout = 28;
constexpr int kCurlGotNothing = 52;
constexpr int kCurlSendError = 55;
constexpr int kCurlRecvError = 56;

constexpr bool transientCurlCode(int code) {
    return code == kCurlCouldntResolveHost || code == kCurlCouldntConnect || code == kCurlPartialFile ||
           code == kCurlTimeout || code == kCurlGotNothing || code == kCurlSendError || code == kCurlRecvError;
}

constexpr bool transientHttpStatus(long status) { return status == 429 || (status >= 500 && status <= 599); }

constexpr bool shouldRetryTransport(bool cancelled, bool overflow, int curlCode, long httpStatus) {
    if (cancelled || overflow) return false;
    if (curlCode != 0) return transientCurlCode(curlCode);
    return transientHttpStatus(httpStatus);
}

} // namespace desknx::update
