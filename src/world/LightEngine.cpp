#include "world/LightEngine.h"

#include "block/Blocks.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>

namespace world {
namespace {

inline std::size_t cellIndex(int x, int y, int z, int sx, int sz) {
    return (static_cast<std::size_t>(y) * sz + z) * sx + x;
}

// Dense per-id caches: block ids are uint16, so a flat array beats hash
// lookups in the inner BFS loop (~3.5M queries per chunk field).
struct OpacityCache {
    std::vector<int> values = std::vector<int>(65536, -1);
    int get(std::uint16_t id) {
        int& slot = values[id];
        if (slot < 0) slot = lightOpacityForBlock(id);
        return slot;
    }
};

struct EmissionCache {
    std::vector<int> values = std::vector<int>(65536, -1);
    int get(std::uint16_t id) {
        int& slot = values[id];
        if (slot < 0) slot = lightEmissionForBlock(id);
        return slot;
    }
};

} // namespace

int lightOpacityForBlock(std::uint16_t id) {
    if (id == 0) return 0;
    const block::BlockDefinition& def = block::Blocks::fromRawId(id);
    const std::string& n = def.name;
    if (n == "minecraft:cave_air" || n == "minecraft:void_air") return 0;
    if (def.fluid) return 2;
    if (n.find("leaves") != std::string::npos) return 1;
    if (n.find("glass") != std::string::npos ||
        n.find("_ice") != std::string::npos || n == "minecraft:ice" ||
        n.find("carpet") != std::string::npos) return 0;
    // Packed ice / blue ice are solid=1 but still translucent to light in
    // Java (opacity comes from the block's light properties, not solidity);
    // keep them at a low value like glass.
    if (n.find("ice") != std::string::npos) return 0;
    return def.solid ? 15 : 0;
}

int lightEmissionForBlock(std::uint16_t id) {
    if (id == 0) return 0;
    const block::BlockDefinition& def = block::Blocks::fromRawId(id);
    const std::string& n = def.name;
    // Java Block.getLuminance values for the common emitters.
    static const std::unordered_map<std::string, int> kEmitters = {
        {"minecraft:torch", 14}, {"minecraft:soul_torch", 10},
        {"minecraft:redstone_torch", 7}, {"minecraft:lantern", 15},
        {"minecraft:soul_lantern", 10}, {"minecraft:glowstone", 15},
        {"minecraft:sea_lantern", 15}, {"minecraft:shroomlight", 15},
        {"minecraft:jack_o_lantern", 15}, {"minecraft:lava", 15},
        {"minecraft:fire", 15}, {"minecraft:soul_fire", 10},
        {"minecraft:magma_block", 3},
        {"minecraft:glow_lichen", 7}, {"minecraft:end_rod", 14},
        {"minecraft:beacon", 15}, {"minecraft:conduit", 15},
        {"minecraft:crying_obsidian", 10}, {"minecraft:respawn_anchor", 15},
        {"minecraft:redstone_block", 9}, {"minecraft:bell", 4},
        {"minecraft:brewing_stand", 1}, {"minecraft:enchanting_table", 7},
        {"minecraft:sea_pickle", 6}, {"minecraft:frogspawn", 0},
        {"minecraft:candle", 3}, {"minecraft:soul_campfire", 10},
        {"minecraft:campfire", 15}, {"minecraft:redstone_lamp", 15},
        {"minecraft:note_block", 0}, {"minecraft:sculk_sensor", 0},
        {"minecraft:sculk_shrieker", 0}, {"minecraft:sculk", 1},
        {"minecraft:ochre_froglight", 15}, {"minecraft:verdant_froglight", 15},
        {"minecraft:pearlescent_froglight", 15},
    };
    // Switchable emitters only glow in their "on" state; the state key
    // carries lit=true/false (candles, redstone lamps/torches).
    if (n.find("candle") != std::string::npos ||
        n.find("redstone_lamp") != std::string::npos ||
        n.find("redstone_torch") != std::string::npos) {
        const std::string key = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(id & 0xFFFF));
        if (key.find("lit=true") == std::string::npos) return 0;
        if (n.find("candle") != std::string::npos) return 3;
        if (n.find("redstone_lamp") != std::string::npos) return 15;
        return 7; // redstone torch
    }
    if (const auto it = kEmitters.find(n); it != kEmitters.end())
        return it->second;
    return 0;
}

LightField computeLightField(const std::uint16_t* blocks,
                             int sx, int sy, int sz,
                             int originX, int originY, int originZ) {
    LightField field;
    field.sx = sx; field.sy = sy; field.sz = sz;
    field.ox = originX; field.oy = originY; field.oz = originZ;
    const std::size_t count = static_cast<std::size_t>(sx) * sy * sz;
    field.data.assign(count, 0);

    OpacityCache opacity;
    EmissionCache emission;

    // --- Sky light: every column's top cell is seeded 15 (the sky above),
    // then propagates down and sideways with opacity attenuation.
    std::vector<std::uint8_t> sky(count, 0);
    {
        std::queue<std::uint32_t> queue;
        for (int z = 0; z < sz; ++z)
            for (int x = 0; x < sx; ++x) {
                const std::size_t top = cellIndex(x, sy - 1, z, sx, sz);
                sky[top] = 15;
                queue.push(static_cast<std::uint32_t>(top));
            }
        static const int kDirs[6][3] = {
            {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        while (!queue.empty()) {
            const std::uint32_t packed = queue.front();
            queue.pop();
            const int level = sky[packed];
            if (level <= 1) continue;
            const int x = static_cast<int>(packed % sx);
            const int rem = static_cast<int>(packed / sx);
            const int z = rem % sz;
            const int y = rem / sz;
            for (const auto& d : kDirs) {
                const int nx = x + d[0], ny = y + d[1], nz = z + d[2];
                if (nx < 0 || nx >= sx || ny < 0 || ny >= sy || nz < 0 || nz >= sz)
                    continue;
                const std::size_t ni = cellIndex(nx, ny, nz, sx, sz);
                const int op = opacity.get(blocks[ni]);
                // Java SkyLightEngine: light moving straight DOWN through a
                // transparent block does not decrease — open columns stay at
                // 15 all the way to the ground and 1-wide shafts carry full
                // skylight to the bottom.
                const int cost = (d[1] == -1 ? op : op + 1);
                const int next = level - cost;
                if (next <= 0 || next <= sky[ni]) continue;
                sky[ni] = static_cast<std::uint8_t>(next);
                queue.push(static_cast<std::uint32_t>(ni));
            }
        }
    }

    // --- Block light: BFS from emissive blocks.
    std::vector<std::uint8_t> block(count, 0);
    {
        std::queue<std::uint32_t> queue;
        for (std::size_t i = 0; i < count; ++i) {
            const int e = emission.get(blocks[i]);
            if (e > 0) {
                block[i] = static_cast<std::uint8_t>(e);
                queue.push(static_cast<std::uint32_t>(i));
            }
        }
        static const int kDirs[6][3] = {
            {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        while (!queue.empty()) {
            const std::uint32_t packed = queue.front();
            queue.pop();
            const int level = block[packed];
            if (level <= 1) continue;
            const int x = static_cast<int>(packed % sx);
            const int rem = static_cast<int>(packed / sx);
            const int z = rem % sz;
            const int y = rem / sz;
            for (const auto& d : kDirs) {
                const int nx = x + d[0], ny = y + d[1], nz = z + d[2];
                if (nx < 0 || nx >= sx || ny < 0 || ny >= sy || nz < 0 || nz >= sz)
                    continue;
                const std::size_t ni = cellIndex(nx, ny, nz, sx, sz);
                const int cost = opacity.get(blocks[ni]) + 1;
                const int next = level - cost;
                if (next <= 0 || next <= block[ni]) continue;
                block[ni] = static_cast<std::uint8_t>(next);
                queue.push(static_cast<std::uint32_t>(ni));
            }
        }
    }

    for (std::size_t i = 0; i < count; ++i)
        field.data[i] = static_cast<std::uint8_t>((sky[i] << 4) | block[i]);
    return field;
}

void LightField::sample(double wx, double wy, double wz,
                        float& sky, float& block) const {
    const int x = static_cast<int>(std::floor(wx)) - ox;
    const int y = static_cast<int>(std::floor(wy)) - oy;
    const int z = static_cast<int>(std::floor(wz)) - oz;
    if (x < 0 || x >= sx || y < 0 || y >= sy || z < 0 || z >= sz) {
        // Outside the computed region (world edge / not yet meshed): treat
        // as open sky so border chunks don't render artificially dark.
        sky = 1.0f;
        block = 0.0f;
        return;
    }
    const std::uint8_t v = data[cellIndex(x, y, z, sx, sz)];
    sky = static_cast<float>(v >> 4) / 15.0f;
    block = static_cast<float>(v & 15) / 15.0f;
}

} // namespace world
