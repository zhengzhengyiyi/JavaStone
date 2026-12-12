#include "world/gen/NetherBiomeRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace world::gen {
namespace {

constexpr NetherBiomeDefinition kBiomes[] = {
    {NetherBiomeId::NetherWastes, "nether_wastes"},
    {NetherBiomeId::SoulSandValley, "soul_sand_valley"},
    {NetherBiomeId::CrimsonForest, "crimson_forest"},
    {NetherBiomeId::WarpedForest, "warped_forest"},
    {NetherBiomeId::BasaltDeltas, "basalt_deltas"},
};

struct NoisePoint {
    float temperature;
    float humidity;
    float altitude;
    float weirdness;
};

constexpr NoisePoint kBiomePoints[] = {
    { 0.0f,  0.0f,  0.0f,  0.0f},
    { 0.0f, -0.5f,  0.0f,  0.0f},
    { 0.4f,  0.0f,  0.0f,  0.0f},
    { 0.0f,  0.5f,  0.0f,  0.0f},
    {-0.5f,  0.0f, -0.8f,  0.0f},
};

std::uint64_t hashNether(std::int64_t seed, int worldX, int worldZ, int octave) {
    std::uint64_t value = static_cast<std::uint64_t>(seed);
    value ^= static_cast<std::uint64_t>(octave) * 0x9E3779B97F4A7C15ULL;
    value ^= static_cast<std::uint64_t>(worldX) * 0xC2B2AE3D27D4EB4FULL;
    value ^= static_cast<std::uint64_t>(worldZ) * 0x165667B19E3779F9ULL;
    value ^= value >> 30;
    value *= 0xBF58476D1CE4E5B9ULL;
    value ^= value >> 27;
    value *= 0x94D049BB133111EBULL;
    value ^= value >> 31;
    return value;
}

float smoothNoise(std::int64_t seed, int worldX, int worldZ, int octave) {
    const float scale = 1.0f / (128.0f * (1 << std::min(3, octave)));
    const int gx = static_cast<int>(std::floor(worldX * scale));
    const int gz = static_cast<int>(std::floor(worldZ * scale));

    float sum = 0.0f;
    float weight = 0.0f;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int cx = gx + dx;
            const int cz = gz + dz;
            const std::uint64_t h = hashNether(seed, cx, cz, octave);
            const float randomX = (h & 0xFFFFULL) / 65535.0f;
            const float randomZ = ((h >> 16) & 0xFFFFULL) / 65535.0f;
            const float cellX = cx + randomX;
            const float cellZ = cz + randomZ;
            const float px = worldX * scale;
            const float pz = worldZ * scale;
            const float dxp = px - cellX;
            const float dzp = pz - cellZ;
            float distance = dxp * dxp + dzp * dzp;
            distance = std::max(distance, 0.0001f);
            const float influence = 1.0f / distance;
            const float value = ((h >> 32) & 0xFFFFULL) / 32767.5f - 1.0f;
            sum += value * influence;
            weight += influence;
        }
    }
    return weight > 0.0f ? sum / weight : 0.0f;
}

} // namespace

NetherBiomeId netherBiomeIdForCoordinates(
    std::int64_t seed, int worldX, int worldZ) {
    const float temperature =
        smoothNoise(seed, worldX, worldZ, 0) * 0.8f +
        smoothNoise(seed + 1, worldX, worldZ, 1) * 0.2f;
    const float humidity =
        smoothNoise(seed + 11, worldX, worldZ, 0) * 0.8f +
        smoothNoise(seed + 12, worldX, worldZ, 1) * 0.2f;
    const float altitude =
        smoothNoise(seed + 21, worldX, worldZ, 0) * 0.8f +
        smoothNoise(seed + 22, worldX, worldZ, 1) * 0.2f;
    const float weirdness =
        smoothNoise(seed + 31, worldX, worldZ, 0) * 0.8f +
        smoothNoise(seed + 32, worldX, worldZ, 1) * 0.2f;

    int closest = 0;
    float closestDistance = 1.0e30f;
    for (int i = 0; i < 5; ++i) {
        const float dt = temperature - kBiomePoints[i].temperature;
        const float dh = humidity - kBiomePoints[i].humidity;
        const float da = altitude - kBiomePoints[i].altitude;
        const float dw = weirdness - kBiomePoints[i].weirdness;
        const float distance = dt * dt + dh * dh + da * da + dw * dw;
        if (distance < closestDistance) {
            closestDistance = distance;
            closest = i;
        }
    }
    return kBiomes[closest].id;
}

const NetherBiomeDefinition& netherBiomeForCoordinates(
    std::int64_t seed, int worldX, int worldZ) {
    const NetherBiomeId id = netherBiomeIdForCoordinates(seed, worldX, worldZ);
    for (const auto& biome : kBiomes)
        if (biome.id == id) return biome;
    return kBiomes[0];
}

const char* netherBiomeName(NetherBiomeId id) {
    for (const auto& biome : kBiomes)
        if (biome.id == id) return biome.name;
    return kBiomes[0].name;
}

} // namespace world::gen
