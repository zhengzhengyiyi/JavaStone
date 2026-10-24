#pragma once

#include <cstdint>
#include <memory>

// Forward declarations
class BlockState;
class Blocks;

namespace world {
namespace gen {
namespace chunk {

/**
 * ChunkGeneratorConfig holds configuration for chunk generation.
 * This mirrors the Java ChunkGeneratorConfig class from Minecraft.
 */
class ChunkGeneratorConfig {
public:
    ChunkGeneratorConfig();

    // Structure spacing parameters
    int getVillageDistance();
    int getVillageSeparation();
    int getOceanMonumentSpacing();
    int getOceanMonumentSeparation();
    int getStrongholdDistance();
    int getStrongholdCount();
    int getStrongholdSpread();
    int getTempleDistance();
    int getTempleSeparation();
    int getShipwreckSpacing();
    int getShipwreckSeparation();
    int getOceanRuinSpacing();
    int getOceanRuinSeparation();
    int getEndCityDistance();
    int getEndCitySeparation();
    int getMansionDistance();
    int getMansionSeparation();

    // Default block states
    BlockState* getDefaultBlock();
    BlockState* getDefaultFluid();
    void setDefaultBlock(BlockState* state);
    void setDefaultFluid(BlockState* state);

    // World bounds
    int getMaxY();
    int getMinY();

protected:
    int villageDistance_;
    int villageSeparation_;
    int oceanMonumentSpacing_;
    int oceanMonumentSeparation_;
    int strongholdDistance_;
    int strongholdCount_;
    int strongholdSpread_;
    int templeDistance_;
    int templeSeparation_;
    int shipwreckSpacing_;
    int shipwreckSeparation_;
    int oceanRuinSpacing_;
    int oceanRuinSeparation_;
    int endCityDistance_;
    int endCitySeparation_;
    int mansionDistance_;
    int mansionSeparation_;
    BlockState* defaultBlock_;
    BlockState* defaultFluid_;
};

} // namespace chunk
} // namespace gen
} // namespace world
