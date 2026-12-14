#pragma once

#include <cstdint>
#include <vector>

namespace network { struct WorldSnapshot; }

namespace world {

/**
 * ChunkSerializer serializes generated terrain into block and biome arrays.
 * This mirrors the Java ChunkSerializer class from Minecraft.
 */
class ChunkSerializer {
public:
    static std::vector<std::uint8_t> serialize(const network::WorldSnapshot& snapshot,
                                               int chunkX, int chunkZ,
                                               std::int64_t lastUpdate = 0);
    static bool deserialize(const std::vector<std::uint8_t>& nbt,
                            int chunkX, int chunkZ,
                            network::WorldSnapshot& snapshot);
    static std::vector<std::uint16_t> generateBlockVolume(std::int64_t worldSeed, int originX, int originZ,
                                                          int width, int depth, int minY, int height);
    // Same generation, writing into a caller-owned buffer so hot callers
    // (the speedrun seed search) can reuse one allocation across probes
    // instead of faulting a fresh multi-MB vector every call.
    static void generateBlockVolumeInto(std::int64_t worldSeed, int originX, int originZ,
                                        int width, int depth, int minY, int height,
                                        std::vector<std::uint16_t>& blocks);
    // Generates one overworld chunk (16x16x256, layout y*16*16+z*16+x)
    // with a full chunk of margin on every side, then crops the center.
    // Java features read/write across chunk borders — lava lakes, for
    // example, fail validation outright when the blob's boundary reads
    // return air outside a bare 16x16 volume, so live chunks must be
    // generated with neighbor context like the big probe volumes.
    static std::vector<std::uint16_t> generateOverworldChunkBlocks(
        std::int64_t worldSeed, int chunkX, int chunkZ);
    static std::vector<std::uint8_t> generateBiomeMap(std::int64_t worldSeed, int originX, int originZ,
                                                      int width, int depth);
    static int findSpawnHeight(std::int64_t worldSeed, int spawnX, int spawnZ);
    // Topmost solid terrain Y at a world column — deterministic per
    // (seed, x, z), independent of the chunk being generated.
    static int terrainSurfaceY(std::int64_t worldSeed, int worldX, int worldZ);
    // Same as terrainSurfaceY but skips cells carved away by caves, matching
    // the block volume structures actually place into. Returns the topmost
    // non-air block (Java WORLD_SURFACE_WG semantics — includes water).
    static int surfaceYAfterCaves(std::int64_t worldSeed, int worldX, int worldZ);
    // Like surfaceYAfterCaves but returns the topmost non-fluid block, i.e.
    // the seabed/ground under water (Java OCEAN_FLOOR_WG semantics).
    static int surfaceYAfterCavesSolid(std::int64_t worldSeed, int worldX, int worldZ);
    // Topmost motion-blocking (solid or fluid) block excluding leaves —
    // Java MOTION_BLOCKING_NO_LEAVES semantics. Used by structure pieces
    // that snap to the ground (swamp hut, jungle temple). Returns the
    // block's own Y (Java heightmap value is one higher).
    static int motionBlockingNoLeavesY(std::int64_t worldSeed, int worldX, int worldZ);
    // Nether terrain (simplified Java NetherChunkGenerator): netherrack
    // highlands over a lava sea, bedrock floor/ceiling, 3-D cave carving,
    // glowstone and nether quartz ore. Biome map is uniformly "nether".
    static std::vector<std::uint16_t> generateNetherBlockVolume(std::int64_t worldSeed,
                                                              int originX, int originZ,
                                                              int width, int depth,
                                                              int minY, int height);
    static std::vector<std::uint8_t> generateNetherBiomeMap(std::int64_t worldSeed,
                                                           int originX, int originZ,
                                                           int width, int depth);
    // End terrain: Java FloatingIslandsChunkGenerator — the same
    // SurfaceChunkGenerator density pipeline as the overworld with the
    // End's noise constants, driven by TheEndBiomeSource.method_8757 as
    // the island-depth field. Includes EndSpikeFeature obsidian pillars
    // and EndIslandFeature satellite islands. Biome map is uniformly
    // "the_end".
    static std::vector<std::uint16_t> generateEndBlockVolume(std::int64_t worldSeed,
                                                           int originX, int originZ,
                                                           int width, int depth,
                                                           int minY, int height);
    // Topmost solid Y at an End column (Java getHeightOnGround for the
    // floating-islands generator); 0 when the column is all air.
    static int endSurfaceY(std::int64_t worldSeed, int worldX, int worldZ);
    // One EndSpikeFeature.Spike: obsidian pillar position/size.
    struct EndSpikeInfo {
        int centerX = 0, centerZ = 0;
        int radius = 0, height = 0;
        bool guarded = false;
    };
    // The 10 EndSpikeFeature pillars for a world seed (SpikeCache order).
    static std::vector<EndSpikeInfo> endSpikes(std::int64_t worldSeed);
    // True when an End-city start chunk at (chunkX, chunkZ) passes the
    // same gates generation applies: outside the main island, END_CITY
    // biome (f8757 >= 0) and generation height >= 60. Used by /locate.
    static bool endCityStartChunkValid(std::int64_t worldSeed,
                                       int chunkX, int chunkZ);
    static std::vector<std::uint8_t> generateEndBiomeMap(std::int64_t worldSeed,
                                                       int originX, int originZ,
                                                       int width, int depth);
};

} // namespace world
