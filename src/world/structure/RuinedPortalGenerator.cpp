#include "world/structure/RuinedPortalGenerator.h"

#include "block/BlockClass.h"
#include "block/Blocks.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace world::structure {
namespace {

// Java StructuresConfig.RUINED_PORTAL = StructureConfig(40, 15, 34222645).
constexpr int kSpacing = 40;
constexpr int kSeparation = 15;
constexpr int kSeedModifier = 34222645;
constexpr int kScanChunks = 3; // portals are <= ~32 blocks across

const char* const kCommonTemplates[] = {
    "portal_1",  "portal_2",  "portal_3",  "portal_4",  "portal_5",
    "portal_6",  "portal_7",  "portal_8",  "portal_9",  "portal_10",
};
const char* const kRareTemplates[] = {
    "giant_portal_1", "giant_portal_2", "giant_portal_3",
};

// Java RuinedPortalStructurePiece.VerticalPlacement ordinals.
enum class VPlacement {
    OnLandSurface = 0,
    PartlyBuried = 1,
    OnOceanFloor = 2,
    InMountain = 3,
    Underground = 4,
    InNether = 5,
};

// Java RuinedPortalFeature.Type ordinals.
enum class PortalType {
    Standard = 0,
    Desert = 1,
    Jungle = 2,
    Swamp = 3,
    Mountain = 4,
    Ocean = 5,
    Nether = 6,
};

struct PortalProps {
    bool cold = false;
    float mossiness = 0.2f;
    bool airPocket = false;
    bool overgrown = false;
    bool vines = false;
    bool replaceWithBlackstone = false;
};

struct PortalPlan {
    PortalType type = PortalType::Standard;
    VPlacement vp = VPlacement::OnLandSurface;
    PortalProps props;
};

// Java DefaultBiomeFeatures per-biome RUINED_PORTAL assignments
// (biome class -> configured Type). Overworld only; the nether pass
// always uses Type.NETHER. Returns nullptr for biomes without it.
const PortalType* portalTypeForBiome(const std::string& b) {
    static const std::unordered_map<std::string, PortalType> kMap = {
        {"badlands", PortalType::Standard},
        {"badlands_plateau", PortalType::Mountain},
        {"bamboo_jungle", PortalType::Jungle},
        {"bamboo_jungle_hills", PortalType::Jungle},
        {"beach", PortalType::Standard},
        {"birch_forest", PortalType::Standard},
        {"birch_forest_hills", PortalType::Standard},
        {"cold_ocean", PortalType::Ocean},
        {"dark_forest", PortalType::Standard},
        {"dark_forest_hills", PortalType::Standard},
        {"deep_cold_ocean", PortalType::Ocean},
        {"deep_frozen_ocean", PortalType::Ocean},
        {"deep_lukewarm_ocean", PortalType::Ocean},
        {"deep_ocean", PortalType::Ocean},
        {"deep_warm_ocean", PortalType::Ocean},
        {"desert", PortalType::Desert},
        {"desert_hills", PortalType::Desert},
        {"desert_lakes", PortalType::Desert},
        {"eroded_badlands", PortalType::Mountain},
        {"flower_forest", PortalType::Standard},
        {"forest", PortalType::Standard},
        {"frozen_ocean", PortalType::Ocean},
        {"frozen_river", PortalType::Standard},
        {"giant_spruce_taiga", PortalType::Standard},
        {"giant_spruce_taiga_hills", PortalType::Standard},
        {"giant_tree_taiga", PortalType::Standard},
        {"giant_tree_taiga_hills", PortalType::Standard},
        {"gravelly_mountains", PortalType::Mountain},
        {"ice_spikes", PortalType::Standard},
        {"jungle", PortalType::Jungle},
        {"jungle_edge", PortalType::Jungle},
        {"jungle_hills", PortalType::Jungle},
        {"lukewarm_ocean", PortalType::Ocean},
        {"modified_badlands_plateau", PortalType::Mountain},
        {"modified_gravelly_mountains", PortalType::Mountain},
        {"modified_jungle", PortalType::Jungle},
        {"modified_jungle_edge", PortalType::Jungle},
        {"modified_wooded_badlands_plateau", PortalType::Mountain},
        {"mountain_edge", PortalType::Mountain},
        {"mountains", PortalType::Mountain},
        {"mushroom_field_shore", PortalType::Standard},
        {"mushroom_fields", PortalType::Standard},
        {"ocean", PortalType::Ocean},
        {"plains", PortalType::Standard},
        {"river", PortalType::Standard},
        {"savanna", PortalType::Standard},
        {"savanna_plateau", PortalType::Mountain},
        {"shattered_savanna", PortalType::Mountain},
        {"shattered_savanna_plateau", PortalType::Mountain},
        {"snowy_beach", PortalType::Standard},
        {"snowy_mountains", PortalType::Mountain},
        {"snowy_taiga", PortalType::Standard},
        {"snowy_taiga_hills", PortalType::Standard},
        {"snowy_taiga_mountains", PortalType::Mountain},
        {"snowy_tundra", PortalType::Standard},
        {"stone_shore", PortalType::Mountain},
        {"sunflower_plains", PortalType::Standard},
        {"swamp", PortalType::Swamp},
        {"swamp_hills", PortalType::Swamp},
        {"taiga", PortalType::Standard},
        {"taiga_hills", PortalType::Standard},
        {"taiga_mountains", PortalType::Mountain},
        {"tall_birch_forest", PortalType::Standard},
        {"tall_birch_hills", PortalType::Standard},
        {"warm_ocean", PortalType::Ocean},
        {"wooded_badlands_plateau", PortalType::Mountain},
        {"wooded_hills", PortalType::Standard},
        {"wooded_mountains", PortalType::Mountain},
    };
    const auto it = kMap.find(b);
    return it != kMap.end() ? &it->second : nullptr;
}


// Java Structure.method_27267 + mirrorBoundingBox: world-space AABB of
// the rotated/mirrored template, offset by (cx, cy, cz).
struct Box {
    int minX = 0, minY = 0, minZ = 0;
    int maxX = 0, maxY = 0, maxZ = 0;
    int countX() const { return maxX - minX + 1; }
    int countY() const { return maxY - minY + 1; }
    int countZ() const { return maxZ - minZ + 1; }
};

// Java Direction vectors (x, z only).
struct Dir2 { int x, z; };
constexpr Dir2 kNorth{0, -1}, kEast{1, 0}, kSouth{0, 1}, kWest{-1, 0};

// Direction.rotate(BlockRotation): horizontal dirs only.
Dir2 rotateDirCW90(Dir2 d) { // N->E->S->W->N
    if (d.x == 0 && d.z == -1) return kEast;
    if (d.x == 1 && d.z == 0) return kSouth;
    if (d.x == 0 && d.z == 1) return kWest;
    return kNorth;
}
Dir2 rotateDirCCW90(Dir2 d) { // N->W->S->E->N
    if (d.x == 0 && d.z == -1) return kWest;
    if (d.x == -1 && d.z == 0) return kSouth;
    if (d.x == 0 && d.z == 1) return kEast;
    return kNorth;
}

Box computeBox(int sizeX, int sizeY, int sizeZ, int rot, int mirror,
               int cx, int cy, int cz) {
    const bool quarter = (rot == 1 || rot == 3);
    const int sx = quarter ? sizeZ : sizeX;
    const int sy = sizeY;
    const int sz = quarter ? sizeX : sizeZ;
    const int k = sx - 1, l = sy - 1, m = sz - 1;
    const int i = sizeX / 2, j = sizeZ / 2; // pivot (blockPos2)

    Box b;
    switch (rot) {
        case 0: b = {0, 0, 0, k, l, m}; break;
        case 2: b = {i + i - k, 0, j + j - m, i + i, l, j + j}; break;
        case 3: b = {i - j, 0, i + j - m, i - j + k, l, i + j}; break;
        default: b = {i + j - k, 0, j - i, i + j, l, j - i + m}; break; // rot 1
    }

    // Java mirrorBoundingBox for FRONT_BACK (mirror==2); portals never
    // use LEFT_RIGHT.
    if (mirror == 2) {
        int ox = 0, oz = 0;
        if (rot == 1 || rot == 3) {
            const Dir2 d = rot == 1 ? rotateDirCW90(kWest)
                                    : rotateDirCCW90(kWest);
            ox = d.x * m;
            oz = d.z * m;
        } else if (rot == 2) {
            ox = kEast.x * k; // EAST * offsetX
            oz = kEast.z * k;
        } else {
            ox = kWest.x * k; // WEST * offsetX
            oz = kWest.z * k;
        }
        b.minX += ox; b.maxX += ox;
        b.minZ += oz; b.maxZ += oz;
    }
    b.minX += cx; b.maxX += cx;
    b.minY += cy; b.maxY += cy;
    b.minZ += cz; b.maxZ += cz;
    return b;
}

int choose(::Random& rng, int min, int max) {
    return rng.nextInt(max - min + 1) + min;
}

int choosePlacementHeight(::Random& rng, int min, int max) {
    if (min < max) return choose(rng, min, max);
    return max;
}

// Topmost block Y used by the heightmap types: OCEAN_FLOOR_WG ->
// topmost non-fluid, WORLD_SURFACE_WG -> topmost non-air (includes
// water). Nether has no column sampler; its surface heightmap resolves
// to the bedrock roof, so return the volume top.
int topSolidY(const StructureContext& context, int wx, int wz,
              bool oceanFloor) {
    if (context.dimension == 1)
        return context.minY + context.height - 1;
    return oceanFloor
        ? world::ChunkSerializer::surfaceYAfterCavesSolid(context.worldSeed, wx, wz)
        : world::ChunkSerializer::surfaceYAfterCaves(context.worldSeed, wx, wz);
}

// Java RuinedPortalFeature.method_27211 — scans downward from k until
// at least 3 of the 4 bounding-box corners have terrain at height m.
// (Java tests the actual block state at each corner column; the
// deterministic heightmap samplers are the equivalent here.)
int placementY(::Random& rng, VPlacement vp, bool airPocket,
               int centerHM, int boxHeight, const Box& box,
               const StructureContext& context, bool oceanFloor) {
    int k;
    if (vp == VPlacement::InNether) {
        k = airPocket ? choose(rng, 32, 100)
                      : (rng.nextFloat() < 0.5f ? choose(rng, 27, 29)
                                             : choose(rng, 29, 100));
    } else if (vp == VPlacement::InMountain) {
        const int l = centerHM - boxHeight;
        k = choosePlacementHeight(rng, 70, l);
    } else if (vp == VPlacement::Underground) {
        const int l = centerHM - boxHeight;
        k = choosePlacementHeight(rng, 15, l);
    } else {
        k = vp == VPlacement::PartlyBuried
            ? centerHM - boxHeight + choose(rng, 2, 8)
            : centerHM;
    }

    const std::array<Dir2, 4> corners = {{
        {box.minX, box.minZ}, {box.maxX, box.minZ},
        {box.minX, box.maxZ}, {box.maxX, box.maxZ},
    }};
    std::array<int, 4> surf;
    for (int c = 0; c < 4; ++c)
        surf[c] = topSolidY(context, corners[c].x, corners[c].z, oceanFloor);

    int m = k;
    for (; m > 15; --m) {
        int n = 0;
        for (int c = 0; c < 4; ++c) {
            if (surf[c] >= m && ++n == 3) goto done;
        }
    }
done:
    return m;
}

// "k=v;k=v" -> property map (same form as StructureTemplate's helper).
block::Properties propsFromStateKey(const std::string& key) {
    block::Properties props;
    std::size_t start = 0;
    while (start <= key.size()) {
        const std::size_t sep = key.find(';', start);
        const std::string token = key.substr(
            start, sep == std::string::npos ? std::string::npos : sep - start);
        const std::size_t eq = token.find('=');
        if (eq != std::string::npos)
            props[token.substr(0, eq)] = token.substr(eq + 1);
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
    return props;
}

bool isAirName(const std::string& name) {
    return name == "minecraft:air" || name == "minecraft:cave_air" ||
           name == "minecraft:void_air";
}

// Blocks that can carry a LootTable block-entity tag. A processor that
// rewrites the block (e.g. LavaSubmerged -> lava) drops the loot table,
// matching Java where the block entity is only placed with its block.
bool isLootableName(const std::string& name) {
    return name == "minecraft:chest" || name == "minecraft:trapped_chest" ||
           name == "minecraft:barrel" || name == "minecraft:dispenser" ||
           name == "minecraft:dropper" || name == "minecraft:hopper" ||
           name.find("shulker_box") != std::string::npos;
}

// Java MathHelper.hashCode(x, y, z) -> seed for the per-position
// Random used by RuleStructureProcessor / BlockAgeStructureProcessor.
std::int64_t javaPosHash(int x, int y, int z) {
    const std::int64_t xi = static_cast<std::int32_t>(
        static_cast<std::int64_t>(x) * 3129871LL);
    std::uint64_t l = static_cast<std::uint64_t>(xi) ^
                      static_cast<std::uint64_t>(static_cast<std::int64_t>(z) *
                                                 116129781LL) ^
                      static_cast<std::uint64_t>(static_cast<std::int64_t>(y));
    l = l * 42317861ULL + l * 11ULL;
    return static_cast<std::int64_t>(l >> 16);
}

::Random posRandom(int x, int y, int z) {
    return ::Random(javaPosHash(x, y, z));
}

// Mutable view over the chunk volume for processor/post-pass reads.
struct Volume {
    StructureContext& ctx;
    std::size_t index(int x, int y, int z) const {
        const int lx = x - ctx.originX;
        const int lz = z - ctx.originZ;
        const int ly = y - ctx.minY;
        if (lx < 0 || lx >= ctx.width || lz < 0 || lz >= ctx.depth ||
            ly < 0 || ly >= ctx.height)
            return static_cast<std::size_t>(-1);
        return (static_cast<std::size_t>(ly) * ctx.depth + lz) * ctx.width + lx;
    }
    std::uint16_t get(int x, int y, int z) const {
        const std::size_t i = index(x, y, z);
        return i == static_cast<std::size_t>(-1) ? 0 : ctx.blocks[i];
    }
    std::string nameAt(int x, int y, int z) const {
        return block::Blocks::fromRawId(get(x, y, z)).name;
    }
    void set(int x, int y, int z, std::uint16_t id) {
        const std::size_t i = index(x, y, z);
        if (i != static_cast<std::size_t>(-1)) ctx.blocks[i] = id;
    }
};

std::uint16_t blockId(const std::string& name) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, {}));
}

std::uint16_t stateId(const std::string& name,
                      const block::Properties& props) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, props));
}

const char* const kStairFacings[] = {"north", "east", "south", "west"};
const char* const kStairHalves[] = {"top", "bottom"};

block::Properties randomStairProps(::Random& rng) {
    block::Properties p;
    p["facing"] = kStairFacings[rng.nextInt(4)];
    p["half"] = kStairHalves[rng.nextInt(2)];
    p["shape"] = "straight";
    return p;
}

struct StateChoice {
    std::string name;
    block::Properties props;
};

StateChoice randomState(::Random& rng, const std::vector<StateChoice>& states) {
    return states[static_cast<std::size_t>(rng.nextInt(
        static_cast<int>(states.size())))];
}

// Java BlockAgeStructureProcessor.process — mossy/cracked replacements
// for the stone family, driven by per-position randomness.
void applyBlockAge(::Random& rng, const PortalProps& props,
                   std::string& name, block::Properties& p) {
    const float moss = props.mossiness;
    auto finish = [&](const std::vector<StateChoice>& regular,
                      const std::vector<StateChoice>& mossy) {
        const auto& pick = rng.nextFloat() < moss ? mossy : regular;
        const StateChoice s = randomState(rng, pick);
        name = s.name;
        p = s.props;
    };

    if (name == "minecraft:stone_bricks" || name == "minecraft:stone" ||
        name == "minecraft:chiseled_stone_bricks") {
        if (rng.nextFloat() >= 0.5f) return;
        StateChoice cracked{"minecraft:cracked_stone_bricks", {}};
        StateChoice mossyBrick{"minecraft:mossy_stone_bricks", {}};
        finish({cracked, {"minecraft:stone_brick_stairs", randomStairProps(rng)}},
               {mossyBrick,
                {"minecraft:mossy_stone_brick_stairs", randomStairProps(rng)}});
        return;
    }
    const bool isStairs = name.size() > 7 &&
                          name.compare(name.size() - 7, 7, "_stairs") == 0;
    const bool isSlab = !isStairs && name.size() > 5 &&
                        name.compare(name.size() - 5, 5, "_slab") == 0;
    const bool isWall = !isStairs && !isSlab && name.size() > 5 &&
                        name.compare(name.size() - 5, 5, "_wall") == 0;
    if (isStairs) {
        if (rng.nextFloat() >= 0.5f) return;
        const std::string facing =
            p.count("facing") ? p["facing"] : std::string("north");
        const std::string half = p.count("half") ? p["half"] : std::string("bottom");
        block::Properties mossyStair;
        mossyStair["facing"] = facing;
        mossyStair["half"] = half;
        mossyStair["shape"] = "straight";
        block::Properties slabBottom;
        slabBottom["type"] = "bottom";
        finish({{"minecraft:stone_slab", slabBottom},
                {"minecraft:stone_brick_slab", slabBottom}},
               {{"minecraft:mossy_stone_brick_stairs", mossyStair},
                {"minecraft:mossy_stone_brick_slab", slabBottom}});
        return;
    }
    if (isSlab) {
        if (rng.nextFloat() < moss) {
            name = "minecraft:mossy_stone_brick_slab";
            p = {{"type", "bottom"}};
        }
        return;
    }
    if (isWall) {
        if (rng.nextFloat() < moss) {
            name = "minecraft:mossy_stone_brick_wall";
            p.clear();
        }
        return;
    }
    if (name == "minecraft:obsidian" && rng.nextFloat() < 0.15f) {
        name = "minecraft:crying_obsidian";
        p.clear();
    }
}

// Java BlackstoneReplacementStructureProcessor replacement map.
const std::unordered_map<std::string, std::string>& blackstoneMap() {
    static const std::unordered_map<std::string, std::string> m = {
        {"minecraft:cobblestone", "minecraft:blackstone"},
        {"minecraft:mossy_cobblestone", "minecraft:blackstone"},
        {"minecraft:stone", "minecraft:polished_blackstone"},
        {"minecraft:stone_bricks", "minecraft:polished_blackstone_bricks"},
        {"minecraft:mossy_stone_bricks", "minecraft:polished_blackstone_bricks"},
        {"minecraft:cobblestone_stairs", "minecraft:blackstone_stairs"},
        {"minecraft:mossy_cobblestone_stairs", "minecraft:blackstone_stairs"},
        {"minecraft:stone_stairs", "minecraft:polished_blackstone_stairs"},
        {"minecraft:stone_brick_stairs", "minecraft:polished_blackstone_brick_stairs"},
        {"minecraft:mossy_stone_brick_stairs", "minecraft:polished_blackstone_brick_stairs"},
        {"minecraft:cobblestone_slab", "minecraft:blackstone_slab"},
        {"minecraft:mossy_cobblestone_slab", "minecraft:blackstone_slab"},
        {"minecraft:smooth_stone_slab", "minecraft:polished_blackstone_slab"},
        {"minecraft:stone_slab", "minecraft:polished_blackstone_slab"},
        {"minecraft:stone_brick_slab", "minecraft:polished_blackstone_brick_slab"},
        {"minecraft:mossy_stone_brick_slab", "minecraft:polished_blackstone_brick_slab"},
        {"minecraft:stone_brick_wall", "minecraft:polished_blackstone_brick_wall"},
        {"minecraft:mossy_stone_brick_wall", "minecraft:polished_blackstone_brick_wall"},
        {"minecraft:cobblestone_wall", "minecraft:blackstone_wall"},
        {"minecraft:mossy_cobblestone_wall", "minecraft:blackstone_wall"},
        {"minecraft:chiseled_stone_bricks", "minecraft:chiseled_polished_blackstone"},
        {"minecraft:cracked_stone_bricks", "minecraft:cracked_polished_blackstone_bricks"},
        {"minecraft:iron_bars", "minecraft:chain"},
    };
    return m;
}

void applyBlackstone(std::string& name, block::Properties& p) {
    const auto it = blackstoneMap().find(name);
    if (it == blackstoneMap().end()) return;
    name = it->second;
    // Java copies FACING/HALF/TYPE only; shape etc. reset to defaults.
    block::Properties np;
    if (p.count("facing")) np["facing"] = p["facing"];
    if (p.count("half")) np["half"] = p["half"];
    if (p.count("type")) np["type"] = p["type"];
    p = std::move(np);
}

// Java Block.isShapeFullCube(outlineShape) approximation: solid blocks
// that are not partial shapes (slabs/stairs/walls/fences/panes).
bool isFullCube(const std::string& name) {
    static const char* const kPartial[] = {
        "_slab", "_stairs", "_wall", "fence", "pane", "carpet",
        "torch", "button", "pressure_plate", "rail", "_door",
        "trapdoor", "_bed", "_sign", "_banner", "_skull", "_head",
        "ladder", "vine", "lily_pad", "snow", "sapling", "flower",
        "mushroom", "seagrass", "kelp", "coral", "_lever", "_anvil",
        "comparator", "repeater", "hopper", "_shulker_box",
    };
    for (const char* frag : kPartial)
        if (name.find(frag) != std::string::npos) return false;
    return block::Blocks::fromRawId(
               static_cast<std::uint16_t>(block::Blocks::getId(name))).solid;
}

// One template entry after the full processor chain, still in
// template space (pre mirror/rotation of block props).
struct PendingWrite {
    int x, y, z;
    std::string name;          // empty => skip
    block::Properties props;
    bool isAir = false;        // surviving air entry -> writes 0
    // Block-entity loot table ("chests/ruined_portal") carried through
    // the processor chain; recorded when the container block survives.
    std::string lootTable;
};

void processPortal(StructureContext& context, const PortalPlan& plan,
                   const std::shared_ptr<StructureTemplate>& tpl,
                   int rotation, int mirror, int posX, int posY, int posZ,
                   Volume& vol, std::vector<PendingWrite>& out) {
    const int px = tpl->sizeX / 2;
    const int pz = tpl->sizeZ / 2;
    const bool airPocket = plan.props.airPocket;
    const bool oceanFloorVP = plan.vp == VPlacement::OnOceanFloor;

    for (const auto& e : tpl->entries) {
        // Structure-block DATA markers never produce blocks in portal
        // templates (no loot); skip like the Java ignore processor.
        if (!e.metadata.empty()) continue;

        // Java Structure.transform: mirror on raw local coords, then
        // rotation about the pivot, then offset by pos.
        int mx = e.x, mz = e.z;
        if (mirror == 2) mx = -mx;        // FRONT_BACK negates x
        else if (mirror == 1) mz = -mz;   // LEFT_RIGHT negates z
        int tx, tz;
        switch (rotation) {
            case 1: tx = px + pz - mz; tz = pz - px + mx; break; // CW90
            case 2: tx = 2 * px - mx; tz = 2 * pz - mz; break;  // 180
            case 3: tx = px - pz + mz; tz = px + pz - mx; break;// CCW90
            default: tx = mx; tz = mz; break;
        }
        const int wx = posX + tx;
        const int wy = posY + e.y;
        const int wz = posZ + tz;
        if (wx < context.originX || wx >= context.originX + context.width ||
            wz < context.originZ || wz >= context.originZ + context.depth ||
            wy < context.minY || wy >= context.minY + context.height)
            continue;

        // Resolve the template-space block state.
        if (tpl->palettes.empty()) continue;
        const auto& pal = tpl->palettes[0];
        const std::uint16_t raw =
            e.state < pal.size() ? pal[e.state] : 0;
        std::string name;
        block::Properties props;
        if (raw != 0) {
            name = block::Blocks::getName(static_cast<block::BlockId>(raw));
            props = propsFromStateKey(
                block::Blocks::stateKeyOf(static_cast<block::BlockId>(raw)));
        } else {
            if (!tpl->paletteNames.empty() && !tpl->paletteNames[0].empty() &&
                e.state < tpl->paletteNames[0].size())
                name = tpl->paletteNames[0][e.state];
        }

        const bool templateAir = e.isAir || isAirName(name);
        // BlockIgnoreStructureProcessor: IGNORE_AIR_AND_STRUCTURE_BLOCKS
        // when !airPocket (skip air), IGNORE_STRUCTURE_BLOCKS when
        // airPocket (air is placed -> carved).
        if (templateAir && !airPocket) continue;
        if (name == "minecraft:structure_block" ||
            name == "minecraft:structure_void" ||
            name == "minecraft:jigsaw")
            continue;

        // RuleStructureProcessor — first matching rule wins; one
        // per-position Random shared by the rules (Java semantics).
        {
            ::Random rng = posRandom(wx, wy, wz);
            if (name == "minecraft:gold_block" && rng.nextFloat() < 0.3f) {
                name = "minecraft:air";
                props.clear();
            } else if (name == "minecraft:lava") {
                if (oceanFloorVP) {
                    name = "minecraft:magma_block";
                    props.clear();
                } else if (plan.props.cold) {
                    name = "minecraft:netherrack";
                    props.clear();
                } else if (rng.nextFloat() < 0.2f) {
                    name = "minecraft:magma_block";
                    props.clear();
                }
            } else if (!plan.props.cold && name == "minecraft:netherrack" &&
                       rng.nextFloat() < 0.07f) {
                name = "minecraft:magma_block";
                props.clear();
            }
        }

        // BlockAgeStructureProcessor (mossiness).
        ::Random ageRng = posRandom(wx, wy, wz);
        applyBlockAge(ageRng, plan.props, name, props);

        // LavaSubmergedBlockStructureProcessor: a non-full-cube block
        // placed inside lava becomes lava.
        if (vol.nameAt(wx, wy, wz) == "minecraft:lava" &&
            !isFullCube(name)) {
            name = "minecraft:lava";
            props.clear();
        }

        // BlackstoneReplacementStructureProcessor (nether type only).
        if (plan.props.replaceWithBlackstone) applyBlackstone(name, props);

        PendingWrite w;
        w.x = wx; w.y = wy; w.z = wz;
        w.isAir = isAirName(name);
        if (!w.isAir) {
            w.name = name;
            w.props = std::move(props);
            if (!e.lootTable.empty() && isLootableName(name))
                w.lootTable = e.lootTable;
        }
        out.push_back(std::move(w));
    }
}

// Resolve a template-space (name, props) to the final world block id:
// Java applies state.mirror(mirror).rotate(rotation) at write time.
std::uint16_t finalStateId(const std::string& name,
                           block::Properties props, int rotation,
                           int mirror) {
    if (isAirName(name)) return 0;
    // Mirror facing props first (FRONT_BACK flips east<->west,
    // LEFT_RIGHT flips north<->south — same convention as
    // StructureTemplate::placeAnchored).
    if (mirror != 0) {
        auto it = props.find("facing");
        if (it != props.end()) {
            if (mirror == 1) {
                if (it->second == "north") it->second = "south";
                else if (it->second == "south") it->second = "north";
            } else {
                if (it->second == "east") it->second = "west";
                else if (it->second == "west") it->second = "east";
            }
        }
    }
    const block::BlockClass* cls = block::blockClassFor(name);
    if (cls && rotation != 0) props = cls->rotate(props, rotation);
    return stateId(name, props);
}

// ---- Post-placement passes (RuinedPortalStructurePiece.generate) ----

int baseHeight(const StructureContext& context, int x, int z,
               VPlacement vp) {
    return topSolidY(context, x, z, vp == VPlacement::OnOceanFloor);
}

void placeNetherrackBottom(::Random& rng, const PortalProps& props,
                           Volume& vol, int x, int y, int z) {
    const std::uint16_t id =
        (!props.cold && rng.nextFloat() < 0.07f)
            ? blockId("minecraft:magma_block")
            : blockId("minecraft:netherrack");
    vol.set(x, y, z, id);
}

void updateNetherracks(::Random& rng, const PortalProps& props,
                       Volume& vol, int x, int y, int z) {
    placeNetherrackBottom(rng, props, vol, x, y, z);
    for (int i = 8; i > 0 && rng.nextFloat() < 0.5f; --i) {
        --y;
        placeNetherrackBottom(rng, props, vol, x, y, z);
    }
}

bool canFillNetherrack(const StructureContext& context, VPlacement vp,
                       Volume& vol, int x, int y, int z) {
    const std::string n = vol.nameAt(x, y, z);
    if (n == "minecraft:air" || n.empty()) return false;
    if (n == "minecraft:obsidian") return false;
    if (vp != VPlacement::InNether && n == "minecraft:lava") return false;
    (void)context;
    return true;
}

void placeNetherrackBase(::Random& rng, const StructureContext& context,
                         const PortalPlan& plan, Volume& vol, const Box& box) {
    const bool bl = plan.vp == VPlacement::OnLandSurface ||
                    plan.vp == VPlacement::OnOceanFloor;
    const int i = box.minX + box.countX() / 2;
    const int j = box.minZ + box.countZ() / 2;
    static const float kFalloff[] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                     1.0f, 0.9f, 0.9f, 0.8f, 0.7f, 0.6f,
                                     0.4f, 0.2f};
    constexpr int k = 14;
    const int l = (box.countX() + box.countZ()) / 2;
    const int m = rng.nextInt(std::max(1, 8 - l / 2));

    for (int o = i - k; o <= i + k; ++o) {
        for (int p = j - k; p <= j + k; ++p) {
            const int q = std::abs(o - i) + std::abs(p - j);
            const int r = std::max(0, q + m);
            if (r >= k) continue;
            const float f = kFalloff[r];
            if (!(rng.nextDouble() < static_cast<double>(f))) continue;
            const int s = baseHeight(context, o, p, plan.vp);
            const int t = bl ? s : std::min(box.minY, s);
            if (std::abs(t - box.minY) > 3) continue;
            if (!canFillNetherrack(context, plan.vp, vol, o, t, p)) continue;
            placeNetherrackBottom(rng, plan.props, vol, o, t, p);
            if (plan.props.overgrown) {
                // generateOvergrownLeaves on the same position.
                if (rng.nextFloat() < 0.5f &&
                    vol.nameAt(o, t, p) == "minecraft:netherrack" &&
                    vol.nameAt(o, t + 1, p) == "minecraft:air") {
                    vol.set(o, t + 1, p, blockId("minecraft:jungle_leaves"));
                }
            }
            updateNetherracks(rng, plan.props, vol, o, t - 1, p);
        }
    }
}

void updateNetherracksInBound(::Random& rng, const StructureContext& context,
                              const PortalPlan& plan, Volume& vol,
                              const Box& box) {
    for (int x = box.minX + 1; x < box.maxX; ++x) {
        for (int z = box.minZ + 1; z < box.maxZ; ++z) {
            if (vol.nameAt(x, box.minY, z) != "minecraft:netherrack") continue;
            updateNetherracks(rng, plan.props, vol, x, box.minY - 1, z);
        }
    }
    (void)context;
}

// Java generateVines: random horizontal direction, air neighbour on a
// full face gets a vine pointing back at the solid block.
void generateVines(::Random& rng, Volume& vol, int x, int y, int z) {
    const std::string here = vol.nameAt(x, y, z);
    if (here == "minecraft:air" || here == "minecraft:vine" ||
        vol.get(x, y, z) == 0)
        return;
    static const Dir2 kDirs[] = {kNorth, kEast, kSouth, kWest};
    const Dir2 d = kDirs[rng.nextInt(4)];
    const int nx = x + d.x, nz = z + d.z;
    if (vol.get(nx, y, nz) != 0) return; // neighbour must be air
    // isFaceFullSquare approximation: solid blocks have a full face.
    if (!block::Blocks::fromRawId(vol.get(x, y, z)).solid) return;

    // Vine prop = facing of direction.getOpposite() (the prop names
    // the direction the vine connects toward).
    const Dir2 opp{-d.x, -d.z};
    block::Properties props = {
        {"north", "false"}, {"east", "false"},
        {"south", "false"}, {"west", "false"}, {"up", "false"},
    };
    std::string propName;
    if (opp.x == 0 && opp.z == -1) propName = "north";
    else if (opp.x == 1 && opp.z == 0) propName = "east";
    else if (opp.x == 0 && opp.z == 1) propName = "south";
    else propName = "west";
    props[propName] = "true";
    vol.set(nx, y, nz, stateId("minecraft:vine", props));
}

void generateOvergrownLeaves(::Random& rng, Volume& vol, int x, int y, int z) {
    if (rng.nextFloat() < 0.5f &&
        vol.nameAt(x, y, z) == "minecraft:netherrack" &&
        vol.nameAt(x, y + 1, z) == "minecraft:air") {
        vol.set(x, y + 1, z, blockId("minecraft:jungle_leaves"));
    }
}

// Java post-generate passes over the piece bounding box.
void postProcess(::Random& rng, const StructureContext& context,
                 const PortalPlan& plan, Volume& vol, const Box& box) {
    placeNetherrackBase(rng, context, plan, vol, box);
    updateNetherracksInBound(rng, context, plan, vol, box);
    if (plan.props.vines || plan.props.overgrown) {
        for (int x = box.minX; x <= box.maxX; ++x)
            for (int y = box.minY; y <= box.maxY; ++y)
                for (int z = box.minZ; z <= box.maxZ; ++z) {
                    if (plan.props.vines) generateVines(rng, vol, x, y, z);
                    if (plan.props.overgrown)
                        generateOvergrownLeaves(rng, vol, x, y, z);
                }
    }
}

void runPortal(StructureContext& context, PortalPlan plan,
               int startWorldX, int startWorldZ) {
    ::Random rng = TemplateFeature::structureRandom(
        context.worldSeed, startWorldX, startWorldZ, kSeedModifier);

    // Java Start.init: type-specific vertical placement + properties.
    bool bl = false;
    switch (plan.type) {
        case PortalType::Desert:
            plan.vp = VPlacement::PartlyBuried;
            plan.props.airPocket = false;
            plan.props.mossiness = 0.0f;
            break;
        case PortalType::Jungle:
            plan.vp = VPlacement::OnLandSurface;
            plan.props.airPocket = rng.nextFloat() < 0.5f;
            plan.props.mossiness = 0.8f;
            plan.props.overgrown = true;
            plan.props.vines = true;
            break;
        case PortalType::Swamp:
            plan.vp = VPlacement::OnOceanFloor;
            plan.props.airPocket = false;
            plan.props.mossiness = 0.5f;
            plan.props.vines = true;
            break;
        case PortalType::Mountain:
            bl = rng.nextFloat() < 0.5f;
            plan.vp = bl ? VPlacement::InMountain : VPlacement::OnLandSurface;
            plan.props.airPocket = bl || rng.nextFloat() < 0.5f;
            break;
        case PortalType::Ocean:
            plan.vp = VPlacement::OnOceanFloor;
            plan.props.airPocket = false;
            plan.props.mossiness = 0.8f;
            break;
        case PortalType::Nether:
            plan.vp = VPlacement::InNether;
            plan.props.airPocket = rng.nextFloat() < 0.5f;
            plan.props.mossiness = 0.0f;
            plan.props.replaceWithBlackstone = true;
            break;
        default: // Standard
            bl = rng.nextFloat() < 0.5f;
            plan.vp = bl ? VPlacement::Underground : VPlacement::OnLandSurface;
            plan.props.airPocket = bl || rng.nextFloat() < 0.5f;
            break;
    }

    // Template pick: 5% giant, else one of portal_1..10.
    const bool rare = rng.nextFloat() < 0.05f;
    const char* tplName =
        rare ? kRareTemplates[rng.nextInt(3)]
             : kCommonTemplates[rng.nextInt(10)];
    const int rotation = rng.nextInt(4);
    const int mirror = rng.nextFloat() < 0.5f ? 0 : 2; // NONE / FRONT_BACK

    auto tpl = TemplateFeature::loadTemplate(
        std::string("ruined_portal/") + tplName + ".nbt");
    if (!tpl) return;

    // Java anchors at the chunk's NW corner (ChunkPos.getCenterBlockPos
    // returns getStartX/getStartZ, not +8).
    const int cx = startWorldX;
    const int cz = startWorldZ;

    // Bounding box in "sampling" space (y offset 0); the piece box is the
    // same box shifted by the resolved base Y.
    Box box0 = computeBox(tpl->sizeX, tpl->sizeY, tpl->sizeZ, rotation,
                         mirror, cx, 0, cz);

    // method_27211 inputs: centre-column heightmap - 1 and box height.
    const int centerX = box0.minX + box0.countX() / 2;
    const int centerZ = box0.minZ + box0.countZ() / 2;
    const bool oceanFloorHM = plan.vp == VPlacement::OnOceanFloor;
    const int centerHM = topSolidY(context, centerX, centerZ, oceanFloorHM);
    const int boxHeight = box0.countY();
    const int n = placementY(rng, plan.vp, plan.props.airPocket, centerHM,
                             boxHeight, box0, context, oceanFloorHM);

    // Java: cold only for MOUNTAIN/OCEAN/STANDARD types, sampled at the
    // start position (same column the type was chosen from).
    if (plan.type == PortalType::Mountain || plan.type == PortalType::Ocean ||
        plan.type == PortalType::Standard) {
        const auto& biome = context.biomeAt(cx + 8, cz + 8);
        plan.props.cold = biome.temperature < 0.15f;
    }

    const int posX = cx, posY = n, posZ = cz;
    Box pieceBox = box0;
    pieceBox.minY += n;
    pieceBox.maxY += n;

    Volume vol{context};

    // Phase 1: transform + processor chain for every in-volume entry.
    // Java runs all processors before any writes (LavaSubmerged sees the
    // pre-structure world), so collect pending writes first.
    std::vector<PendingWrite> pending;
    pending.reserve(tpl->entries.size());
    processPortal(context, plan, tpl, rotation, mirror, posX, posY, posZ,
                  vol, pending);
    for (const auto& w : pending) {
        if (w.isAir) {
            vol.set(w.x, w.y, w.z, 0);
        } else {
            vol.set(w.x, w.y, w.z,
                    finalStateId(w.name, w.props, rotation, mirror));
            if (!w.lootTable.empty())
                ChestLoot::record(context.dimension, w.x, w.y, w.z,
                                  w.lootTable, context.worldSeed);
        }
    }

    // Phase 2: netherrack skirt + vines/leaves over the piece bounds.
    ::Random postRng = TemplateFeature::structureRandom(
        context.worldSeed, startWorldX, startWorldZ,
        static_cast<std::int64_t>(kSeedModifier) ^ 0x5DEECE66DLL);
    postProcess(postRng, context, plan, vol, pieceBox);
}

void generateImpl(StructureContext& context, bool nether) {
    TemplateFeature::forEachStart(
        context, kSpacing, kSeparation, kSeedModifier, kScanChunks,
        [&](int wx, int wz) {
            if (nether) return true; // every nether biome has the portal
            return portalTypeForBiome(context.biomeAt(wx, wz).name) != nullptr;
        },
        [&](int startWorldX, int startWorldZ) {
            PortalPlan plan;
            if (nether) {
                plan.type = PortalType::Nether;
            } else {
                const PortalType* t = portalTypeForBiome(
                    context.biomeAt(startWorldX + 8, startWorldZ + 8).name);
                if (!t) return;
                plan.type = *t;
            }
            runPortal(context, plan, startWorldX, startWorldZ);
        });
}

} // namespace

void RuinedPortalGenerator::generate(StructureContext& context) {
    generateImpl(context, false);
}

void RuinedPortalGenerator::generateNether(StructureContext& context) {
    generateImpl(context, true);
}

} // namespace world::structure
