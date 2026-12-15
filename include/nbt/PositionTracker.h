#pragma once

#include <cstdint>
#include <stdexcept>

namespace nbt {

/**
 * Java net.minecraft.nbt.PositionTracker: counts consumed payload bits
 * against a quota. DEFAULT is unlimited; createQuota() throws once the
 * read exceeds maxBytes.
 */
class PositionTracker {
public:
    /** Java PositionTracker.DEFAULT — add() is a no-op. */
    static PositionTracker unlimited() { return PositionTracker(0, true); }
    /** Java new PositionTracker(max). */
    static PositionTracker quota(std::int64_t maxBytes) {
        return PositionTracker(maxBytes, false);
    }

    void add(std::int64_t bits) {
        if (unlimited_) return;
        pos_ += bits / 8;
        if (pos_ > max_) {
            throw std::runtime_error(
                "Tried to read NBT tag that was too big; tried to allocate: " +
                std::to_string(pos_) +
                "bytes where max allowed: " + std::to_string(max_));
        }
    }

private:
    PositionTracker(std::int64_t max, bool unlimited)
        : max_(max), unlimited_(unlimited) {}

    std::int64_t max_ = 0;
    std::int64_t pos_ = 0;
    bool unlimited_ = false;
};

} // namespace nbt
