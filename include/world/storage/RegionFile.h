#pragma once

#include "util/math/ChunkPos.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace nbt {
class CompoundTag;
}

namespace world {
namespace storage {

/**
 * RegionFile stores 32x32 chunks in an Anvil .mca file.
 * This mirrors the Java RegionFile class from Minecraft.
 */
class RegionFile {
public:
    explicit RegionFile(const std::filesystem::path& path);
    ~RegionFile();

    RegionFile(const RegionFile&) = delete;
    RegionFile& operator=(const RegionFile&) = delete;

    void write(const util::math::ChunkPos& chunkPos, const nbt::CompoundTag& tag);
    bool hasChunk(const util::math::ChunkPos& pos) const;

private:
    void write(const util::math::ChunkPos& chunkPos, const std::vector<unsigned char>& compressed);
    void writeSector(int sectorNumber, const std::vector<unsigned char>& data);
    int getSectorData(const util::math::ChunkPos& pos) const;
    void setOffset(const util::math::ChunkPos& chunkPos, int value);
    void setTimestamp(const util::math::ChunkPos& chunkPos, int value);
    int getIndex(const util::math::ChunkPos& pos) const;

    std::fstream file_;
    int offsets_[1024]{};
    int chunkTimestamps_[1024]{};
    std::vector<bool> sectorFree_;
};

} // namespace storage
} // namespace world
