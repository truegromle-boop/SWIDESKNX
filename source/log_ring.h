#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Dependency-free tail buffer and snapshot scheduling helpers shared by the
// Switch logger and host-side tests. No libnx or dynamic allocations here.
namespace desknx::logring {

class TailBuffer {
public:
    static constexpr size_t kCapacity = 64u * 1024u;

    void clear() {
        start_ = 0;
        len_ = 0;
    }

    // Append bytes to the tail. On overflow drop the oldest bytes and then
    // skip up to and including the next newline so the buffer starts on a
    // whole line (or becomes empty if no newline remains).
    void append(const char *data, size_t len) {
        if (!data || len == 0) return;
        bool overflowed = false;
        if (len > kCapacity) {
            data += len - kCapacity;
            len = kCapacity;
            start_ = 0;
            len_ = 0;
            overflowed = true;
        } else if (len_ + len > kCapacity) {
            const size_t drop = len_ + len - kCapacity;
            start_ = (start_ + drop) % kCapacity;
            len_ -= drop;
            overflowed = true;
        }

        const size_t tail = (start_ + len_) % kCapacity;
        const size_t first = std::min(len, kCapacity - tail);
        std::memcpy(buf_ + tail, data, first);
        if (len > first) std::memcpy(buf_, data + first, len - first);
        len_ += len;

        if (overflowed) {
            size_t trim = 0;
            while (trim < len_ && buf_[(start_ + trim) % kCapacity] != '\n') ++trim;
            if (trim < len_) {
                trim += 1;
                start_ = (start_ + trim) % kCapacity;
                len_ -= trim;
            } else {
                start_ = 0;
                len_ = 0;
            }
        }
    }

    // Copy up to cap bytes in chronological order; returns bytes copied.
    size_t copyTo(char *dst, size_t cap) const {
        if (!dst || cap == 0 || len_ == 0) return 0;
        const size_t n = std::min(len_, cap);
        const size_t first = std::min(n, kCapacity - start_);
        std::memcpy(dst, buf_ + start_, first);
        if (n > first) std::memcpy(dst + first, buf_, n - first);
        return n;
    }

    size_t size() const { return len_; }

private:
    char buf_[kCapacity];
    size_t start_ = 0;
    size_t len_ = 0;
};

constexpr bool snapshotDue(bool armed, bool dirty, uint64_t now, uint64_t last, uint64_t intervalTicks) {
    return armed && dirty && now >= last && now - last >= intervalTicks;
}

} // namespace desknx::logring
