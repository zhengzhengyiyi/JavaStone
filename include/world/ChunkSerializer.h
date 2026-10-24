#pragma once

#include "nbt/CompoundTag.h"
#include "util/math/ChunkPos.h"

#include <cstdint>

namespace world {

/**
 * ChunkSerializer serializes chunks to NBT for Anvil region storage.
 * This mirrors the Java ChunkSerializer class from Minecraft.
 */
class ChunkSerializer {
public:
    static nbt::CompoundTag serializeGeneratedChunk(const util::math::ChunkPos& chunkPos, std::int64_t seed);
};

} // namespace world
