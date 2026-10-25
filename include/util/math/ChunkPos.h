#pragma once

#include <functional>

namespace util {
namespace math {

/**
 * ChunkPos represents a position in chunk coordinates.
 */
class ChunkPos {
public:
    int x, z;

    ChunkPos() : x(0), z(0) {}
    ChunkPos(int x, int z) : x(x), z(z) {}

    int getX() const { return x; }
    int getZ() const { return z; }

    long long toLong() const;
    static ChunkPos fromLong(long long pos);
    int getStartX() const;
    int getStartZ() const;
    int getEndX() const;
    int getEndZ() const;

    bool operator==(const ChunkPos& other) const;
    bool operator!=(const ChunkPos& other) const;
};

} // namespace math
} // namespace util

// Hash specialization for ChunkPos
namespace std {
    template<>
    struct hash<util::math::ChunkPos> {
        size_t operator()(const util::math::ChunkPos& pos) const {
            return (size_t)pos.toLong();
        }
    };
}
