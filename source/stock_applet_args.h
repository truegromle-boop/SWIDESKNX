#pragma once

#include <cstdint>

namespace desknx::stockapplet {

constexpr uint32_t hosVersion(uint32_t major, uint32_t minor, uint32_t micro) {
    return (major << 16) | (minor << 8) | micro;
}

// ControllerSupport LibraryApplet API version (libnx hid_la.c).
constexpr uint32_t hidLaVersion(uint32_t hos) {
    if (hos >= hosVersion(11, 0, 0)) return 0x8;
    if (hos >= hosVersion(8, 0, 0)) return 0x7;
    if (hos >= hosVersion(6, 0, 0)) return 0x5;
    if (hos >= hosVersion(3, 0, 0)) return 0x4;
    return 0x3;
}

// MyPage (friends) common args version and input layout (libnx friends_la.c).
constexpr uint32_t friendsLaVersion(uint32_t hos) {
    return hos >= hosVersion(9, 0, 0) ? 0x10000u : 0x1u;
}

constexpr bool friendsUsesV1Arg(uint32_t hos) { return hos < hosVersion(9, 0, 0); }

// MiiEdit input version (libnx mii_la.c).
constexpr uint32_t miiAppletInputVersion(uint32_t hos) {
    return hos >= hosVersion(10, 2, 0) ? 0x4u : 0x3u;
}

// ControllerSupport V3 input layout on pre-8.0.0 (libnx hid_la.c).
constexpr bool hidUsesV3Arg(uint32_t hos) { return hos < hosVersion(8, 0, 0); }

} // namespace desknx::stockapplet
