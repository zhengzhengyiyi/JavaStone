#include "util/math/ChunkPos.h"

namespace util {
namespace math {

long long ChunkPos::toLong() const {
    return ((long long)x & 4294967295L) | (((long long)z & 4294967295L) << 32);
}

ChunkPos ChunkPos::fromLong(long long pos) {
    return ChunkPos((int)(pos & 4294967295L), (int)((pos >> 32) & 4294967295L));
}

int ChunkPos::getStartX() const {
    return x << 4;
}

int ChunkPos::getStartZ() const {
    return z << 4;
}

int ChunkPos::getEndX() const {
    return (x << 4) + 15;
}

int ChunkPos::getEndZ() const {
    return (z << 4) + 15;
}

bool ChunkPos::operator==(const ChunkPos& other) const {
    return x == other.x && z == other.z;
}

bool ChunkPos::operator!=(const ChunkPos& other) const {
    return !(*this == other);
}

} // namespace math
} // namespace util
