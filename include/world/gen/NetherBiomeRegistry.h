#pragma once

#include <cstdint>
#include <string>

namespace world::gen {

enum class NetherBiomeId : std::uint8_t {
    NetherWastes = 8,
    SoulSandValley = 170,
    CrimsonForest = 171,
    WarpedForest = 172,
    BasaltDeltas = 173,
};

struct NetherBiomeDefinition {
    NetherBiomeId id;
    const char* name;
};

const NetherBiomeDefinition& netherBiomeForCoordinates(
    std::int64_t seed, int worldX, int worldZ);

NetherBiomeId netherBiomeIdForCoordinates(
    std::int64_t seed, int worldX, int worldZ);

const char* netherBiomeName(NetherBiomeId id);

} // namespace world::gen
