#pragma once

#include <cstdint>
#include <string>

namespace world::gen {
struct BiomeDefinition;
}

class Random;
namespace Math {
class BlockPos;
}

namespace world::gen::feature {

// Heightmap types used by decorators and features (Java Heightmap.Type
// subset — the _WG worldgen variants).
enum class HeightmapKind {
    WORLD_SURFACE_WG,
    OCEAN_FLOOR_WG,
    MOTION_BLOCKING,
    MOTION_BLOCKING_NO_LEAVES
};

// The slice of Java's IWorld + ChunkGenerator that Decorator and Feature
// implementations touch. During world generation this is backed by the
// chunk's block volume; the same interface could later be backed by a
// live ServerWorld region.
class FeatureWorld {
public:
    virtual ~FeatureWorld() = default;

    // Java IWorld.getBlockState — returns air (0) outside the volume.
    virtual std::uint16_t getBlock(int x, int y, int z) const = 0;

    // Java IWorld.setBlockState — writes are clamped to the volume.
    virtual void setBlock(int x, int y, int z, std::uint16_t blockId) = 0;

    // Java IWorld.getTop(Heightmap.Type, x, z): the world-Y one above the
    // topmost block matching the heightmap predicate (the first air cell
    // above the surface), matching Java's stored heightmap value.
    virtual int topY(HeightmapKind kind, int x, int z) const = 0;

    virtual int seaLevel() const = 0;
    virtual int maxY() const = 0;
    virtual int minY() const = 0;

    // Java IWorld.getBiome(x, z).
    virtual const BiomeDefinition& biomeAt(int x, int z) const = 0;

    // Java IWorld.getLightLevel(LightType.SKY, pos) — 0 or 15 is enough
    // for the feature predicates that use it.
    virtual int skyLight(int x, int y, int z) const = 0;

    // Java Chunk.getStructureReferences — LakeFeature refuses to place
    // inside chunks containing a village. Always false until the
    // structure-start data is exposed to the feature pass.
    virtual bool hasVillageStructure(int chunkX, int chunkZ) const {
        (void)chunkX; (void)chunkZ; return false;
    }
};

// Block-material helpers mirroring Java's Material / Block predicates.
bool isAirBlock(std::uint16_t id);
bool isFluidBlock(std::uint16_t id);
bool isSolidBlock(std::uint16_t id);
bool isNaturalDirtBlock(std::uint16_t id);
// OreFeatureConfig.Target.NATURAL_STONE predicate.
bool isNaturalStoneBlock(std::uint16_t id);
bool isWaterBlock(std::uint16_t id);

} // namespace world::gen::feature
