#pragma once

#include <cstdint>
#include <memory>
#include <vector>

// Forward declarations
class Biome;
class BiomeSource;
class Chunk;
class ChunkPos;
class BlockPos;
class IWorld;
class ServerWorld;
class ChunkRegion;
class StructureManager;
class StructureFeature;
class FeatureConfig;
class ConfiguredCarver;
class EntityCategory;
class BlockBox;
class World;

namespace world {
namespace gen {
namespace chunk {

/**
 * ChunkGenerator is the abstract base class for all chunk generators.
 * This mirrors the Java ChunkGenerator class from Minecraft.
 */
template<typename C>
class ChunkGenerator {
public:
    ChunkGenerator(IWorld* world, BiomeSource* biomeSource, C* config);

    // Core generation methods
    void populateBiomes(Chunk* chunk);
    virtual void carve(Chunk* chunk, int carverStep);
    virtual void generateFeatures(ChunkRegion* region);
    virtual void buildSurface(Chunk* chunk) = 0;
    virtual void populateEntities(ChunkRegion* region);
    virtual void populateNoise(IWorld* world, Chunk* chunk) = 0;

    // Structure methods
    BlockPos* locateStructure(World* world, const std::string& id, BlockPos* center, int radius, bool skipExistingChunks);
    void setStructureStarts(Chunk* chunk, ChunkGenerator* chunkGenerator, StructureManager* structureManager);
    void addStructureReferences(IWorld* world, Chunk* chunk);
    bool hasStructure(Biome* biome, StructureFeature* structureFeature);
    FeatureConfig* getStructureConfig(Biome* biome, StructureFeature* structureFeature);

    // Accessors
    C* getConfig();
    BiomeSource* getBiomeSource();
    int64_t getSeed();
    int getSeaLevel();
    int getMaxY();
    virtual int getSpawnHeight();
    virtual void spawnEntities(ServerWorld* world, bool spawnMonsters, bool spawnAnimals);
    std::vector<void*> getEntitySpawnList(EntityCategory* category, BlockPos* pos);

protected:
    IWorld* world_;
    int64_t seed_;
    BiomeSource* biomeSource_;
    C* config_;

    Biome* getDecorationBiome(Chunk* chunk);
    Biome* getDecorationBiome(ChunkRegion* region, BlockPos* pos);
};

} // namespace chunk
} // namespace gen
} // namespace world
