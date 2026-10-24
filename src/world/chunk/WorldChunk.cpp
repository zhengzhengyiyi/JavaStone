#include "world/chunk/WorldChunk.h"
#include "util/math/BlockPos.h"
#include "util/math/ChunkPos.h"

namespace world {
namespace chunk {

world::chunk::ChunkSection* WorldChunk::EMPTY_SECTION = nullptr;

WorldChunk::WorldChunk(World* world, Math::ChunkPos* chunkPos, Biome** biomes)
    : WorldChunk(world, chunkPos, biomes, nullptr, nullptr, nullptr, 0L, nullptr, nullptr) {
}

WorldChunk::WorldChunk(World* world, Math::ChunkPos* chunkPos, Biome** biomes, UpgradeData* upgradeData,
                       TickScheduler<BlockState>* tickScheduler, TickScheduler<Fluid>* tickScheduler2,
                       std::int64_t inhabitedTime, world::chunk::ChunkSection** chunkSections, Consumer<WorldChunk>* consumer) {
    this->world_ = world;
    this->pos_ = chunkPos;
    this->upgradeData_ = upgradeData;
    this->biomeArray_ = biomes;
    this->blockTickScheduler_ = tickScheduler;
    this->fluidTickScheduler_ = tickScheduler2;
    this->inhabitedTime_ = inhabitedTime;
    this->loadToWorldConsumer_ = consumer;

    // Initialize heightmaps
    // for (Heightmap::Type type : Heightmap::Type::values()) {
    //     if (!ChunkStatus::FULL->getHeightmapTypes()->contains(type)) {
    //         continue;
    //     }
    //     heightmaps_[type] = new Heightmap(this, type);
    // }

    // Initialize sections array
    for (int i = 0; i < 16; ++i) {
        sections[i] = nullptr;
    }

    // Copy sections if provided
    if (chunkSections != nullptr) {
        for (int i = 0; i < 16; ++i) {
            sections[i] = chunkSections[i];
        }
    }

    // Initialize entity sections
    for (int i = 0; i < 16; ++i) {
        entitySections_[i] = nullptr; // Will be TypeFilterableList<Entity>
    }

    // Initialize post processing lists
    postProcessingLists_.resize(16);
}

WorldChunk::WorldChunk(World* world, ProtoChunk* protoChunk) {
    // this(world, protoChunk->getPos(), protoChunk->getBiomeArray(), protoChunk->getUpgradeData(),
    //      protoChunk->getBlockTickScheduler(), protoChunk->getFluidTickScheduler(),
    //      protoChunk->getInhabitedTime(), protoChunk->getSectionArray(), nullptr);
    this->world_ = world;
    this->pos_ = nullptr; // Placeholder
    this->biomeArray_ = nullptr;
    this->upgradeData_ = nullptr;
    this->blockTickScheduler_ = nullptr;
    this->fluidTickScheduler_ = nullptr;
    this->inhabitedTime_ = 0;
    this->loadToWorldConsumer_ = nullptr;

    for (int i = 0; i < 16; ++i) {
        sections[i] = nullptr;
        entitySections_[i] = nullptr;
    }
    postProcessingLists_.resize(16);
}

BlockState* WorldChunk::setBlockState(Math::BlockPos* pos, BlockState* state, bool moved) {
    // Implementation will be added when BlockState is available
    return nullptr; // Placeholder
}

void WorldChunk::setBlockEntity(Math::BlockPos* pos, BlockEntity* blockEntity) {
    // Implementation will be added when BlockEntity is available
}

void WorldChunk::addEntity(Entity* entity) {
    // Implementation will be added when Entity is available
}

std::set<Math::BlockPos*> WorldChunk::getBlockEntityPositions() {
    std::set<Math::BlockPos*> positions;
    // for (auto& entry : blockEntities_) {
    //     positions.insert(entry.first);
    // }
    return positions;
}

world::chunk::ChunkSection** WorldChunk::getSectionArray() {
    return sections;
}

LightingProvider* WorldChunk::getLightingProvider() {
    return nullptr; // Placeholder
}

// std::map<Heightmap::Type, Heightmap*> WorldChunk::getHeightmaps() {
//     return heightmaps_;
// }

// void WorldChunk::setHeightmap(Heightmap::Type type, std::int64_t* data) {
//     // Implementation will be added when Heightmap is available
// }

// Heightmap* WorldChunk::getHeightmap(Heightmap::Type type) {
//     auto it = heightmaps_.find(type);
//     if (it != heightmaps_.end()) {
//         return it->second;
//     }
//     return nullptr;
// }

// int WorldChunk::sampleHeightmap(Heightmap::Type type, int x, int z) {
//     // Implementation will be added when Heightmap is available
//     return 0; // Placeholder
// }

Math::ChunkPos* WorldChunk::getPos() {
    return pos_;
}

void WorldChunk::setLastSaveTime(std::int64_t time) {
    lastSaveTime_ = time;
}

std::map<std::string, StructureStart*> WorldChunk::getStructureStarts() {
    return structureStarts_;
}

void WorldChunk::setStructureStarts(std::map<std::string, StructureStart*> starts) {
    structureStarts_ = starts;
}

Biome** WorldChunk::getBiomeArray() {
    return biomeArray_;
}

void WorldChunk::setShouldSave(bool shouldSave) {
    shouldSave_ = shouldSave;
}

bool WorldChunk::needsSaving() {
    return shouldSave_;
}

ChunkStatus* WorldChunk::getStatus() {
    return nullptr; // Placeholder
}

void WorldChunk::removeBlockEntity(Math::BlockPos* pos) {
    blockEntities_.erase(pos);
}

void WorldChunk::setLightingProvider(LightingProvider* provider) {
    // Implementation will be added when LightingProvider is available
}

std::vector<std::vector<std::int16_t>>* WorldChunk::getPostProcessingLists() {
    return &postProcessingLists_;
}

std::vector<Math::BlockPos*> WorldChunk::getLightSourcesStream() {
    std::vector<Math::BlockPos*> sources;
    // Implementation will be added
    return sources;
}

TickScheduler<BlockState>* WorldChunk::getBlockTickScheduler() {
    return blockTickScheduler_;
}

TickScheduler<Fluid>* WorldChunk::getFluidTickScheduler() {
    return fluidTickScheduler_;
}

UpgradeData* WorldChunk::getUpgradeData() {
    return upgradeData_;
}

void WorldChunk::setInhabitedTime(std::int64_t time) {
    inhabitedTime_ = time;
}

std::int64_t WorldChunk::getInhabitedTime() {
    return inhabitedTime_;
}

bool WorldChunk::isLightOn() {
    return isLightOn_;
}

void WorldChunk::setLightOn(bool lightOn) {
    isLightOn_ = lightOn;
}

} // namespace chunk
} // namespace world
