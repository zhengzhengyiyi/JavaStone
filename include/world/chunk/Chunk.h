#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <vector>
#include <bitset>

// Forward declarations
namespace Math {
    class BlockPos;
    class ChunkPos;
}

namespace world {
namespace chunk {
    class ChunkSection;
}
}

class BlockState;
class BlockEntity;
class Entity;
class Biome;
class ChunkStatus;
class LightingProvider;
class Heightmap;
class StructureStart;
template<typename T> class TickScheduler;
class Fluid;
class CompoundTag;
class PacketByteBuf;
class UpgradeData;

namespace world {
namespace chunk {

/**
 * Chunk is the interface for all chunk types in the game.
 * This mirrors the Java Chunk interface from Minecraft.
 */
class Chunk {
public:
    virtual ~Chunk() = default;

    virtual BlockState* setBlockState(Math::BlockPos* pos, BlockState* state, bool moved) = 0;
    virtual void setBlockEntity(Math::BlockPos* pos, BlockEntity* blockEntity) = 0;
    virtual void addEntity(Entity* entity) = 0;

    virtual world::chunk::ChunkSection* getHighestNonEmptySection();
    virtual int getHighestNonEmptySectionYOffset();

    virtual std::set<Math::BlockPos*> getBlockEntityPositions() = 0;
    virtual world::chunk::ChunkSection** getSectionArray() = 0;
    virtual LightingProvider* getLightingProvider() = 0;

    virtual int getLightLevel(Math::BlockPos* pos, int darkness, bool includeSkyLight);

    // Simplified - Heightmap not fully implemented yet
    // virtual std::map<Heightmap::Type, Heightmap*> getHeightmaps() = 0;
    // virtual void setHeightmap(Heightmap::Type type, std::int64_t* data) = 0;
    // virtual Heightmap* getHeightmap(Heightmap::Type type) = 0;
    // virtual int sampleHeightmap(Heightmap::Type type, int x, int z) = 0;

    virtual Math::ChunkPos* getPos() = 0;
    virtual void setLastSaveTime(std::int64_t time) = 0;

    virtual std::map<std::string, StructureStart*> getStructureStarts() = 0;
    virtual void setStructureStarts(std::map<std::string, StructureStart*> starts) = 0;

    virtual Biome* getBiome(Math::BlockPos* pos);
    virtual bool method_12228(int yMin, int yMax);

    virtual Biome** getBiomeArray() = 0;
    virtual void setShouldSave(bool shouldSave) = 0;
    virtual bool needsSaving() = 0;
    virtual ChunkStatus* getStatus() = 0;
    virtual void removeBlockEntity(Math::BlockPos* pos) = 0;
    virtual void setLightingProvider(LightingProvider* provider) = 0;

    virtual void markBlockForPostProcessing(Math::BlockPos* blockPos);
    virtual std::vector<std::vector<std::int16_t>>* getPostProcessingLists() = 0;
    virtual void markBlockForPostProcessing(std::int16_t s, int i);
    virtual void addPendingBlockEntityTag(CompoundTag* compoundTag);

    virtual CompoundTag* getBlockEntityTagAt(Math::BlockPos* pos);
    virtual CompoundTag* method_20598(Math::BlockPos* pos);

    virtual void setBiomeArray(Biome** biomeArray);

    virtual std::vector<Math::BlockPos*> getLightSourcesStream() = 0;
    virtual TickScheduler<BlockState>* getBlockTickScheduler() = 0;
    virtual TickScheduler<Fluid>* getFluidTickScheduler() = 0;

    virtual std::bitset<64> getCarvingMask(int carver);

    virtual UpgradeData* getUpgradeData() = 0;
    virtual void setInhabitedTime(std::int64_t time) = 0;
    virtual std::int64_t getInhabitedTime() = 0;

    static std::vector<std::int16_t> getList(std::vector<std::vector<std::int16_t>>* lists, int index);

    virtual bool isLightOn() = 0;
    virtual void setLightOn(bool lightOn) = 0;
};

} // namespace chunk
} // namespace world
