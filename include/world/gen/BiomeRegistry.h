#pragma once

#include "block/Blocks.h"

#include <cstdint>
#include <string>
#include <vector>

namespace world::gen {

struct BiomeDefinition {
    std::uint8_t id;
    std::string name;
    float temperature;
    float rainfall;
    float baseHeight;
    float heightVariation;
    block::BlockId surfaceBlock;
    block::BlockId subsurfaceBlock;
    block::BlockId underwaterBlock;
};

class BiomeRegistry {
public:
    static const std::vector<BiomeDefinition>& all();
    static const BiomeDefinition& fromRawId(std::uint8_t id);
    static const BiomeDefinition& fromName(const std::string& name);
    static const BiomeDefinition& selectOverworld(double temperatureNoise, double rainfallNoise,
                                                  double continentalNoise, double elevationNoise,
                                                  std::uint32_t variant);
    // Java Biome.getWaterColor() — biome-tinted water surface color.
    static std::uint32_t waterColorFor(std::uint8_t id);
};

}