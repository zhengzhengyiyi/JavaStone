#pragma once

#include "world/chunk/Chunk.h"
#include <map>
#include <vector>
#include <set>

// Forward declarations
class World;
class Heightmap;
class UpgradeData;
class StructureStart;
template<typename T> class TypeFilterableList;
class ProtoChunk;
template<typename T> class TickScheduler;
class Fluid;
class ChunkHolder;
template<typename T> class Consumer;

namespace world {
namespace chunk {
    class ChunkSection;
}
}

namespace world {
namespace chunk {

/**
 * WorldChunk is the main implementation of Chunk for actual world chunks.
 * This mirrors the Java WorldChunk class from Minecraft.
 */
class WorldChunk : public Chunk {
public:
    static world::chunk::ChunkSection* EMPTY_SECTION;

    WorldChunk(World* world, Math::ChunkPos* chunkPos, Biome** biomes);
    WorldChunk(World* world, Math::ChunkPos* chunkPos, Biome** biomes, UpgradeData* upgradeData,
               TickScheduler<BlockState>* tickScheduler, TickScheduler<Fluid>* tickScheduler2,
               std::int64_t inhabitedTime, world::chunk::ChunkSection** chunkSections, Consumer<WorldChunk>* consumer);
    WorldChunk(World* world, ProtoChunk* protoChunk);

    // Chunk interface implementation
    BlockState* setBlockState(Math::BlockPos* pos, BlockState* state, bool moved) override;
    void setBlockEntity(Math::BlockPos* pos, BlockEntity* blockEntity) override;
    void addEntity(Entity* entity) override;

    std::set<Math::BlockPos*> getBlockEntityPositions() override;
    world::chunk::ChunkSection** getSectionArray() override;
    LightingProvider* getLightingProvider() override;

    // Simplified - Heightmap not fully implemented yet
    // std::map<Heightmap::Type, Heightmap*> getHeightmaps() override;
    // void setHeightmap(Heightmap::Type type, std::int64_t* data) override;
    // Heightmap* getHeightmap(Heightmap::Type type) override;
    // int sampleHeightmap(Heightmap::Type type, int x, int z) override;

    Math::ChunkPos* getPos() override;
    void setLastSaveTime(std::int64_t time) override;

    std::map<std::string, StructureStart*> getStructureStarts() override;
    void setStructureStarts(std::map<std::string, StructureStart*> starts) override;

    Biome** getBiomeArray() override;
    void setShouldSave(bool shouldSave) override;
    bool needsSaving() override;
    ChunkStatus* getStatus() override;
    void removeBlockEntity(Math::BlockPos* pos) override;
    void setLightingProvider(LightingProvider* provider) override;

    std::vector<std::vector<std::int16_t>>* getPostProcessingLists() override;

    std::vector<Math::BlockPos*> getLightSourcesStream() override;
    TickScheduler<BlockState>* getBlockTickScheduler() override;
    TickScheduler<Fluid>* getFluidTickScheduler() override;

    UpgradeData* getUpgradeData() override;
    void setInhabitedTime(std::int64_t time) override;
    std::int64_t getInhabitedTime() override;

    bool isLightOn() override;
    void setLightOn(bool lightOn) override;

private:
    world::chunk::ChunkSection* sections[16];
    Biome** biomeArray_;
    std::map<Math::BlockPos*, CompoundTag*> pendingBlockEntityTags_;
    bool loadedToWorld_;
    World* world_;
    // std::map<Heightmap::Type, Heightmap*> heightmaps_; // Commented out - Heightmap not implemented
    UpgradeData* upgradeData_;
    std::map<Math::BlockPos*, BlockEntity*> blockEntities_;
    TypeFilterableList<Entity>* entitySections_[16];
    std::map<std::string, StructureStart*> structureStarts_;
    std::map<std::string, std::set<std::int64_t>> structureReferences_;
    std::vector<std::vector<std::int16_t>> postProcessingLists_;
    TickScheduler<BlockState>* blockTickScheduler_;
    TickScheduler<Fluid>* fluidTickScheduler_;
    bool unsaved_;
    std::int64_t lastSaveTime_;
    bool shouldSave_;
    std::int64_t inhabitedTime_;
    // Supplier<ChunkHolder::LevelType>* levelTypeProvider_;
    Consumer<WorldChunk>* loadToWorldConsumer_;
    Math::ChunkPos* pos_;
    bool isLightOn_;
};

} // namespace chunk
} // namespace world
