#include "world/chunk/Chunk.h"
#include "world/chunk/ChunkSection.h"
#include "util/math/BlockPos.h"
#include "util/math/ChunkPos.h"

namespace world {
namespace chunk {

world::chunk::ChunkSection* Chunk::getHighestNonEmptySection() {
    world::chunk::ChunkSection** chunkSections = getSectionArray();
    for (int i = 15; i >= 0; --i) {
        world::chunk::ChunkSection* chunkSection = chunkSections[i];
        if (chunkSection != nullptr && !chunkSection->isEmpty()) {
            return chunkSection;
        }
    }
    return nullptr;
}

int Chunk::getHighestNonEmptySectionYOffset() {
    world::chunk::ChunkSection* chunkSection = getHighestNonEmptySection();
    return chunkSection == nullptr ? 0 : chunkSection->getYOffset();
}

int Chunk::getLightLevel(Math::BlockPos* pos, int darkness, bool includeSkyLight) {
    LightingProvider* lightingProvider = getLightingProvider();
    // if (lightingProvider == nullptr || !getStatus()->isAtLeast(ChunkStatus::LIGHT)) {
    //     return 0;
    // }
    // int i = includeSkyLight ? lightingProvider->get(LightType::SKY)->getLightLevel(pos) - darkness : 0;
    // int j = lightingProvider->get(LightType::BLOCK)->getLightLevel(pos);
    // return std::max(j, i);
    return 0; // Placeholder
}

Biome* Chunk::getBiome(Math::BlockPos* pos) {
    // int i = pos->getX() & 0xF;
    // int j = pos->getZ() & 0xF;
    // return getBiomeArray()[j << 4 | i];
    return nullptr; // Placeholder
}

bool Chunk::method_12228(int yMin, int yMax) {
    if (yMin < 0) {
        yMin = 0;
    }
    if (yMax >= 256) {
        yMax = 255;
    }
    for (int k = yMin; k <= yMax; k += 16) {
        world::chunk::ChunkSection* section = getSectionArray()[k >> 4];
        if (section != nullptr && !section->isEmpty()) {
            return false;
        }
    }
    return true;
}

void Chunk::markBlockForPostProcessing(Math::BlockPos* blockPos) {
    // LogManager::getLogger()->warn("Trying to mark a block for PostProcessing @ {}, but this operation is not supported.", blockPos);
}

void Chunk::markBlockForPostProcessing(std::int16_t s, int i) {
    getList(getPostProcessingLists(), i).push_back(s);
}

void Chunk::addPendingBlockEntityTag(CompoundTag* compoundTag) {
    // LogManager::getLogger()->warn("Trying to set a BlockEntity, but this operation is not supported.");
}

CompoundTag* Chunk::getBlockEntityTagAt(Math::BlockPos* pos) {
    return nullptr; // Placeholder
}

CompoundTag* Chunk::method_20598(Math::BlockPos* pos) {
    return nullptr; // Placeholder
}

void Chunk::setBiomeArray(Biome** biomeArray) {
    // throw new UnsupportedOperationException();
}

std::bitset<64> Chunk::getCarvingMask(int carver) {
    // throw new RuntimeException("Meaningless in this context");
    return std::bitset<64>(); // Placeholder
}

std::vector<std::int16_t> Chunk::getList(std::vector<std::vector<std::int16_t>>* lists, int index) {
    if ((*lists)[index].empty()) {
        (*lists)[index] = std::vector<std::int16_t>();
    }
    return (*lists)[index];
}

} // namespace chunk
} // namespace world
