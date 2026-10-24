#pragma once

#include <memory>
#include <vector>

// Forward declarations
class Biome;
class BlockPos;

namespace world {
namespace gen {

/**
 * BiomeSource provides biomes for chunk generation.
 * This mirrors the Java BiomeSource class from Minecraft.
 */
class BiomeSource {
public:
    BiomeSource();
    virtual ~BiomeSource() = default;

    // Get biome at a position
    virtual Biome* getBiome(BlockPos* pos) = 0;

    // Sample biomes for a chunk area
    virtual std::vector<Biome*> sampleBiomes(int x, int z, int width, int height);

    // Check if a structure feature exists in this biome source
    virtual bool hasStructureFeature(void* structureFeature);

    // Get structure config for a feature
    virtual void* getStructureFeatureConfig(void* structureFeature);
};

} // namespace gen
} // namespace world
