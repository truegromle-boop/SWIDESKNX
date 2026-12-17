#pragma once

// Pure helpers for the optional DeskNX HOME-menu (qlaunch) package:
//  - PFS0/NSP parsing and file extraction
//  - NPDM patching of Atmosphère's hbloader so its code can be served as the
//    PhotoViewer library applet for applet-mode Homebrew launches.
//
// Kept free of libnx so host tests can cover bounds checks and the NPDM patch.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace desknx::qlaunch {

struct PfsFile {
    std::string name;
    size_t offset = 0; // absolute offset in the PFS0 buffer
    size_t size = 0;
};

inline uint32_t readLe32(const std::string &buf, size_t off) {
    if (off + 4 > buf.size()) return 0;
    return static_cast<uint32_t>(static_cast<unsigned char>(buf[off])) |
           (static_cast<uint32_t>(static_cast<unsigned char>(buf[off + 1])) << 8) |
           (static_cast<uint32_t>(static_cast<unsigned char>(buf[off + 2])) << 16) |
           (static_cast<uint32_t>(static_cast<unsigned char>(buf[off + 3])) << 24);
}

inline uint64_t readLe64(const std::string &buf, size_t off) {
    const uint64_t lo = readLe32(buf, off);
    const uint64_t hi = readLe32(buf, off + 4);
    return lo | (hi << 32);
}

inline bool parsePfs0(const std::string &buf, std::vector<PfsFile> &out) {
    out.clear();
    if (buf.size() < 0x10) return false;
    if (std::memcmp(buf.data(), "PFS0", 4) != 0) return false;
    const uint32_t count = readLe32(buf, 4);
    const uint32_t strings = readLe32(buf, 8);
    if (count == 0 || count > 64) return false;
    const size_t entriesEnd = 0x10 + static_cast<size_t>(count) * 0x18;
    if (entriesEnd > buf.size() || strings > buf.size() - entriesEnd) return false;
    const size_t strBase = entriesEnd;
    const size_t dataBase = entriesEnd + strings;
    for (uint32_t i = 0; i < count; ++i) {
        const size_t e = 0x10 + static_cast<size_t>(i) * 0x18;
        const uint64_t off64 = readLe64(buf, e);
        const uint64_t size64 = readLe64(buf, e + 8);
        const uint32_t nameOff = readLe32(buf, e + 16);
        if (nameOff >= strings) return false;
        size_t nameEnd = strBase + nameOff;
        const size_t strLimit = strBase + strings;
        while (nameEnd < strLimit && buf[nameEnd] != '\0') ++nameEnd;
        if (nameEnd >= strLimit) return false;
        if (off64 > buf.size() - dataBase) return false;
        if (size64 > buf.size() - dataBase - static_cast<size_t>(off64)) return false;
        PfsFile f;
        f.name.assign(buf.data() + strBase + nameOff, nameEnd - (strBase + nameOff));
        f.offset = dataBase + static_cast<size_t>(off64);
        f.size = static_cast<size_t>(size64);
        out.push_back(std::move(f));
    }
    return true;
}

inline bool validateNsp(const std::string &buf) {
    std::vector<PfsFile> files;
    return parsePfs0(buf, files);
}

// Atmosphère's hbl.nsp is a PFS0 with `main` (NSO) and `main.npdm`.
// The NPDM is patched to become an applet in the applet memory pool so it can
// be served as PhotoViewer (title id 010000000000100D) while the applet runs.
inline bool patchNpdmApplicationType(std::vector<uint8_t> &npdm, bool applet) {
    auto readU32 = [&](size_t off, uint32_t &v) -> bool {
        if (off + 4 > npdm.size()) return false;
        std::memcpy(&v, npdm.data() + off, 4);
        return true;
    };
    auto writeU32 = [&](size_t off, uint32_t v) -> bool {
        if (off + 4 > npdm.size()) return false;
        std::memcpy(npdm.data() + off, &v, 4);
        return true;
    };
    if (npdm.size() < 0x80) return false;
    uint32_t magic = 0;
    if (!readU32(0, magic) || magic != 0x4154454Du) return false; // "META"
    uint32_t aciOff = 0, aciSize = 0, acidOff = 0, acidSize = 0;
    if (!readU32(0x70, aciOff) || !readU32(0x74, aciSize) || !readU32(0x78, acidOff) || !readU32(0x7C, acidSize))
        return false;
    if (aciSize < 0x40 || aciOff > npdm.size() - aciSize) return false;
    if (acidSize < 0x240 || acidOff > npdm.size() - acidSize) return false;
    if (!readU32(aciOff, magic) || magic != 0x30494341u) return false;         // "ACI0"
    if (!readU32(acidOff + 0x200, magic) || magic != 0x44494341u) return false; // "ACID"

    auto patchCapList = [&](uint32_t base, size_t descOff) -> bool {
        uint32_t start = 0, bytes = 0;
        if (!readU32(base + descOff, start) || !readU32(base + descOff + 4, bytes)) return false;
        if (bytes == 0 || (bytes % 4) != 0) return false;
        if (start > npdm.size() - base) return false;
        const size_t abs = static_cast<size_t>(base) + start;
        if (bytes > npdm.size() - abs) return false;
        for (size_t off = abs; off + 4 <= abs + bytes; off += 4) {
            uint32_t w = 0;
            if (!readU32(off, w)) return false;
            if ((w & 0x3FFFu) == 0x1FFFu) {
                const uint32_t cap = ((applet ? 2u : 1u) << 14) | 0x1FFFu;
                return writeU32(off, cap);
            }
        }
        return false;
    };
    // ACI0 KAC descriptor is at +0x30; ACID KAC descriptor is at +0x230.
    if (!patchCapList(aciOff, 0x30)) return false;
    if (!patchCapList(acidOff, 0x230)) return false;

    // ACID flags carry AcidFlag_Production (bit0) and PoolPartition (bits 2..5).
    uint32_t flags = 0;
    if (!readU32(acidOff + 0x20C, flags)) return false;
    flags = (flags & ~0x3Cu) | (applet ? 4u : 0u);
    return writeU32(acidOff + 0x20C, flags);
}

inline bool prepareHblApplet(const std::string &nsp, std::string &mainOut, std::string &npdmOut,
                             std::string &error) {
    error.clear();
    mainOut.clear();
    npdmOut.clear();
    std::vector<PfsFile> files;
    if (!parsePfs0(nsp, files)) {
        error = "invalid PFS0";
        return false;
    }
    bool gotMain = false, gotNpdm = false;
    for (const PfsFile &f : files) {
        if (f.name == "main") {
            mainOut.assign(nsp.data() + f.offset, f.size);
            gotMain = mainOut.size() >= 4; // NSO0 header is checked by loader
        } else if (f.name == "main.npdm") {
            std::vector<uint8_t> npdm(nsp.begin() + static_cast<std::ptrdiff_t>(f.offset),
                                      nsp.begin() + static_cast<std::ptrdiff_t>(f.offset + f.size));
            if (!patchNpdmApplicationType(npdm, true)) {
                error = "NPDM patch failed";
                return false;
            }
            npdmOut.assign(reinterpret_cast<const char *>(npdm.data()), npdm.size());
            gotNpdm = true;
        }
    }
    if (!gotMain || !gotNpdm) {
        error = "main/main.npdm missing";
        return false;
    }
    return true;
}

} // namespace desknx::qlaunch
