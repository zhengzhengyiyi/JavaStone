#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include <list>
#include <thread>

#include "util/Random.h"

// Forward declarations
namespace Math {
    class BlockPos;
    class Vec3d;
    enum class Direction;
}

class BlockState;
class Block;
class BlockEntity;
class BlockEntityType;
class Entity;
class EntityType;
class DamageSource;
class PlayerEntity;
class FluidState;
class MapState;
class CompoundTag;
class Packet;
class ParticleEffect;
class RecipeManager;
class Scoreboard;
class MinecraftServer;
class ChunkHolder;
class SoundCategory;
class SoundEvent;
class RegistryTagManager;
class MaterialPredicate;
class Tickable;
class Profiler;
class Biome;
class Dimension;
class DimensionType;
class Explosion;
class ChunkGenerator;
class LevelGeneratorType;
class LevelProperties;
class WorldBorder;
class ChunkManager;
class Chunk;
class WorldChunk;
class ChunkStatus;
class GameRules;
class LightType;
class LocalDifficulty;
class LightingProvider;
class Heightmap;

namespace world {

/**
 * World is the abstract base class for all world types in the game.
 * This mirrors the Java World class from Minecraft.
 */
class World {
public:
    // Static utility methods
    static bool isValid(Math::BlockPos* pos);
    static bool isHeightInvalid(Math::BlockPos* pos);
    static bool isHeightInvalid(int y);

    // Core world methods
    virtual Biome* getBiome(Math::BlockPos* blockPos);
    virtual bool isClient();
    virtual MinecraftServer* getServer();
    
    // Client-only method
    virtual void setDefaultSpawnClient();

    BlockState* getTopNonAirState(Math::BlockPos* blockPos);
    WorldChunk* getWorldChunk(Math::BlockPos* blockPos);
    virtual WorldChunk* getChunk(int i, int j);
    virtual Chunk* getChunk(int chunkX, int chunkZ, ChunkStatus* leastStatus, bool create);

    // Block state management
    virtual bool setBlockState(Math::BlockPos* pos, BlockState* state, int flags);
    virtual bool removeBlock(Math::BlockPos* pos, bool move);
    virtual bool breakBlock(Math::BlockPos* pos, bool bl);
    virtual bool setBlockState(Math::BlockPos* pos, BlockState* blockState);

    virtual void onBlockChanged(Math::BlockPos* pos, BlockState* oldBlock, BlockState* newBlock);
    virtual void updateListeners(Math::BlockPos* pos, BlockState* state1, BlockState* state2, int flags);
    virtual void updateNeighbors(Math::BlockPos* pos, Block* block);
    virtual void checkBlockRerender(Math::BlockPos* pos, BlockState* old, BlockState* updated);
    virtual void updateNeighborsAlways(Math::BlockPos* pos, Block* block);
    virtual void updateNeighborsExcept(Math::BlockPos* pos, Block* sourceBlock, Math::Direction direction);
    virtual void updateNeighbor(Math::BlockPos* sourcePos, Block* sourceBlock, Math::BlockPos* neighborPos);

    // Light and heightmap methods
    virtual int getLightLevel(Math::BlockPos* blockPos, int i);
    virtual int getTop(Heightmap* type, int x, int z);
    virtual int getLightLevel(LightType* type, Math::BlockPos* pos);
    virtual BlockState* getBlockState(Math::BlockPos* pos);
    virtual FluidState* getFluidState(Math::BlockPos* pos);

    // Environment methods
    bool isDay();
    virtual void playSound(PlayerEntity* player, Math::BlockPos* blockPos, SoundEvent* soundEvent, 
                          SoundCategory* soundCategory, float volume, float pitch);
    virtual void playSound(PlayerEntity* player, double x, double y, double z, SoundEvent* soundEvent,
                          SoundCategory* soundCategory, float f, float g);
    virtual void playSoundFromEntity(PlayerEntity* player, Entity* entity, SoundEvent* soundEvent,
                                SoundCategory* soundCategory, float f, float g);
    virtual void playSound(double x, double y, double z, SoundEvent* sound, SoundCategory* soundCategory, 
                          float f, float g, bool bl);

    // Particle methods
    virtual void addParticle(ParticleEffect* parameters, double x, double y, double z, 
                            double velocityX, double velocityY, double velocityZ);
    virtual void addParticle(ParticleEffect* parameters, bool alwaysSpawn, double x, double y, double z,
                            double velocityX, double velocityY, double velocityZ);
    virtual void addImportantParticle(ParticleEffect* parameters, double x, double y, double z,
                                   double velocityX, double velocityY, double velocityZ);

    // Chunk and world access
    virtual ChunkManager* getChunkManager();
    virtual LevelProperties* getProperties();
    virtual Dimension* getDimension();
    virtual Profiler* getProfiler();
    virtual WorldBorder* getBorder();
    virtual int getSeaLevel();

    // Random and thread
    int getLcgBlockSeed();
    void setLcgBlockSeed(int seed);
    Random* getRandom();

    // Block entity management
    virtual BlockEntity* getBlockEntity(Math::BlockPos* pos);
    virtual void addBlockEntity(BlockEntity* blockEntity);
    virtual void removeBlockEntity(Math::BlockPos* pos);
    virtual void tickBlockEntities();
    virtual void tickBlockEntities(std::vector<BlockEntity*>* blockEntities);

    // Entity management
    virtual void addEntity(Entity* entity);
    virtual void removeEntity(Entity* entity);
    virtual std::vector<Entity*> getEntities();
    virtual std::vector<Entity*> getEntitiesByType(EntityType* type);
    virtual Entity* getEntityById(int id);

    // Game rules
    virtual GameRules* getGameRules();

    // Time and weather
    virtual int getTime();
    virtual void setTime(int time);
    virtual long getTimeOfDay();
    virtual void setTimeOfDay(long timeOfDay);
    virtual bool isRaining();
    virtual void setRaining(bool raining);
    virtual bool isThundering();
    virtual void setThundering(bool thundering);

    // Difficulty
    virtual LocalDifficulty* getLocalDifficulty();

    // Structure and map state
    virtual MapState* getMapState(std::string id);
    virtual void registerMapState(MapState* state);

    // Profiling
    virtual void tick();

protected:
    // Protected constructor
    World(LevelProperties* levelProperties, DimensionType* dimensionType,
          std::function<ChunkManager*(World*, Dimension*)> chunkManagerProvider,
          Profiler* profiler, bool isClient);

    // Protected member variables
    std::list<BlockEntity*> blockEntities_;
    std::list<BlockEntity*> tickingBlockEntities_;
    std::list<BlockEntity*> pendingBlockEntities_;
    std::list<BlockEntity*> unloadedBlockEntities_;
    std::int64_t unusedWhite_;
    // std::thread thread_; // Commented out - not needed for placeholder
    int ambientDarkness_;
    int lcgBlockSeed_;
    int unusedIncrement_;
    float rainGradientPrev_;
    float rainGradient_;
    float thunderGradientPrev_;
    float thunderGradient_;
    int ticksSinceLightning_;
    Random* random_;
    Dimension* dimension_;
    ChunkManager* chunkManager_;
    LevelProperties* properties_;
    Profiler* profiler_;
    bool isClient_;
    bool iteratingTickingBlockEntities_;
    WorldBorder* border_;
};

} // namespace world
