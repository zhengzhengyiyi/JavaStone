#include "world/SpeedrunSeedSearch.h"

#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/LootTables.h"
#include "world/WorldGenSettings.h"
#include "world/gen/BiomeLayers.h"
#include "world/gen/BiomeRegistry.h"
#include "world/gen/feature/VanillaFeatures.h"
#include "world/structure/BastionRemnantGenerator.h"
#include "world/structure/NetherFortressGenerator.h"
#include "world/structure/StrongholdGenerator.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/VillageGenerator.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace world {
namespace {

constexpr int kNearBlocks = 64;       // "within 64 blocks" criteria
constexpr int kLavaBlocks = 80;        // lava pool reach (wider than the rest)
constexpr int kStrongholdBlocks = 500; // stronghold distance criterion

// The two block-volume scans (lava pool, iron chest) run fully
// parallel across search workers: lavaPoolNear only reads the volume,
// and ironChestNear collects its chest records through ChestLoot's
// thread-local capture — neither touches shared mutable state.

// Chunk-scan radius (chunks) covering each structure's reach margin.
constexpr int kVillageScanChunks = 9;    // 64 + ~30 village radius
constexpr int kTempleScanChunks = 9;     // 64 + temple half-width
constexpr int kStrongholdScanChunks = 36;// 500/16 + margin
constexpr int kNetherScanChunks = 11;    // 64 + bastion/fortress half-size
constexpr int kPortalScanChunks = 7;     // 64 + ruined portal extent

// Horizontal distance from the world origin (spawn approximation) to a
// chunk centre.
double chunkCenterDist(int chunkX, int chunkZ) {
    return std::hypot(chunkX * 16.0 + 8.0, chunkZ * 16.0 + 8.0);
}

// Lazily-built per-seed biome samplers for the structure biome gates.
// Deliberately NOT the process-wide layeredBiomes() cache — a seed
// search tries thousands of seeds and the cache would grow unboundedly.
struct SeedBiomes {
    std::int64_t seed;
    mutable std::unique_ptr<gen::LayeredBiomeSamplers> samplers;

    explicit SeedBiomes(std::int64_t s) : seed(s) {}

    const gen::BiomeDefinition& at(int x, int z) const {
        if (!samplers) samplers = std::make_unique<gen::LayeredBiomeSamplers>(
            gen::buildLayeredBiomeSamplers(seed));
        return gen::BiomeRegistry::fromRawId(
            static_cast<std::uint8_t>(samplers->cell(x, z)));
    }
};

// Shared spaced-start scan: iterates the spacing-grid REGIONS covering
// chunks [-range, range] (a handful, not every chunk — getSpacedStartChunk
// returns one start per region), applies a cheap distance pre-check,
// then biomeGate + accept on each surviving start chunk. `margin` is
// added to kNearBlocks for the centre-distance test.
template <typename BiomeGate, typename Accept>
bool spacedStartsNear(std::int64_t seed, SeedBiomes& biomes, int range,
                      int spacing, int separation, int salt,
                      double margin, BiomeGate&& biomeGate,
                      Accept&& accept) {
    const int cMin = -range, cMax = range;
    const auto floorDiv = [](int a, int b) {
        return a >= 0 ? a / b : -((-a + b - 1) / b);
    };
    for (int rx = floorDiv(cMin, spacing); rx <= floorDiv(cMax, spacing); ++rx) {
        for (int rz = floorDiv(cMin, spacing); rz <= floorDiv(cMax, spacing); ++rz) {
            // Any chunk inside the region yields the same start.
            const auto [sx, sz] = structure::StructureFeature::
                getSpacedStartChunk(seed, rx * spacing, rz * spacing,
                                    spacing, separation, salt);
            if (sx < cMin || sx > cMax || sz < cMin || sz > cMax) continue;
            if (chunkCenterDist(sx, sz) > kNearBlocks + margin) continue;
            if (!biomeGate(biomes, sx, sz)) continue;
            if (accept(sx, sz)) return true;
        }
    }
    return false;
}

// Desert temple: spaced starts on the 32/8 grid (salt 14357617), gated
// to desert biomes — mirrors StructureManager's desert_pyramid row.
bool desertTempleNear(std::int64_t seed, SeedBiomes& biomes) {
    return spacedStartsNear(seed, biomes, kTempleScanChunks, 32, 8, 14357617,
        /*margin*/ 12.0,
        [](SeedBiomes& b, int sx, int sz) {
            const std::string& biome =
                b.at(sx * 16 + 8, sz * 16 + 8).name;
            return biome == "desert" || biome == "desert_hills" ||
                   biome == "desert_lakes";
        },
        [](int, int) { return true; });
}

// Ruined portal: spaced starts on the 40/15 grid (salt 34222645), no
// start-chance roll, and every overworld biome has a portal type —
// mirrors StructureManager's ruined_portal row.
bool ruinedPortalNear(std::int64_t seed, SeedBiomes& biomes) {
    return spacedStartsNear(seed, biomes, kPortalScanChunks, 40, 15, 34222645,
        /*margin*/ 20.0,
        [](SeedBiomes& b, int sx, int sz) {
            const std::string& biome =
                b.at(sx * 16 + 8, sz * 16 + 8).name;
            return !(biome == "nether" || biome == "the_end" ||
                     biome == "the_void" || biome.find("end_") == 0 ||
                     biome == "small_end_islands");
        },
        [](int, int) { return true; });
}

// Bit per chest-bearing structure type eligible for the iron check.
enum NearChestMask {
    kTempleChest = 1,
    kPortalChest = 2,
    kVillageChest = 4,
};

// Which structure family a recorded loot table belongs to.
int chestTableMask(const std::string& table) {
    if (table.rfind("chests/desert_pyramid", 0) == 0) return kTempleChest;
    if (table.rfind("chests/ruined_portal", 0) == 0) return kPortalChest;
    if (table.rfind("chests/village", 0) == 0) return kVillageChest;
    return 0;
}

// At least one chest belonging to a `mask`-listed structure within 64
// blocks of spawn that (a) survived worldgen un-overwritten and (b)
// rolls more than 5 iron ingots for this seed — AND verifies the lava
// pool criterion on the same real volume: a lava cell within 80 blocks
// with a clear column above (no solid, no water) is a lake you can
// actually see. The decorator pre-filter (lavaPoolNear) already ruled
// out seeds with no surface-positioned candidate, so reaching this
// volume means worldgen gets the final say on whether the lake
// materialised and stayed visible. ChestLoot::record calls during
// generation expose each chest's table and deterministic loot seed.
void nearVolumeChecks(std::int64_t seed, int mask, bool& lavaOk,
                      bool& chestOk) {
    lavaOk = chestOk = false;
    static int ironId = [] {
        if (const auto* def =
                inventory::ItemRegistry::byIdentifier("minecraft:iron_ingot"))
            return def->id;
        return -1;
    }();
    if (ironId < 0) return;

    // Structures within 64 blocks can have chests ~40 blocks inside
    // them; cover radius 104 so every qualifying chest is in-volume
    // (the distance gate below uses the same bound). H MUST match real
    // chunk generation (ChunkManager uses 256): decorators derive
    // placement from FeatureWorld::maxY() = minY+H, so probing with a
    // shorter column tests a different world.
    // startCapture/stopCapture collects THIS thread's chest records so
    // concurrent searches can't see or clobber each other's entries.
    constexpr int kRadius = 104;
    const int size = kRadius * 2;
    ChestLoot::startCapture();
    // Reuse one thread-local buffer — a fresh 22MB vector per probe
    // page-faults every call and dominated search time.
    static thread_local std::vector<std::uint16_t> volume;
    ChunkSerializer::generateBlockVolumeInto(
        seed, -kRadius, -kRadius, size, size, 0, 256, volume);
    const auto& blocks = volume;
    const auto captured = ChestLoot::stopCapture();
    const int W = size, D = size;

    // ---- Lava pool verification ----
    // A VISIBLE surface lake: lava within 80 blocks whose column above
    // contains no solid block and no water (cave_air/air only). The
    // y≈2 aquifer and buried lakes fail immediately on the first solid
    // cell above; underwater lakes fail on the water check.
    // allStateIds() dedupes by name and misses state-variant ids the
    // world actually stores (e.g. lava id 94) — iterate every registry
    // entry instead so every state of the fluid is covered.
    static const std::vector<std::uint8_t> lavaIds = [] {
        std::vector<std::uint8_t> t(65536, 0);
        for (const auto& def : block::Blocks::all())
            if (def.name == "minecraft:lava")
                t[static_cast<std::uint16_t>(def.id)] = 1;
        return t;
    }();
    static const std::vector<std::uint8_t> waterIds = [] {
        std::vector<std::uint8_t> t(65536, 0);
        for (const auto& def : block::Blocks::all())
            if (def.name == "minecraft:water")
                t[static_cast<std::uint16_t>(def.id)] = 1;
        return t;
    }();
    for (int y = 0; y < 256 && !lavaOk; ++y) {
        for (int lz = 0; lz < D && !lavaOk; ++lz) {
            for (int lx = 0; lx < W; ++lx) {
                const std::size_t ci =
                    (static_cast<std::size_t>(y) * D + lz) * W + lx;
                if (!lavaIds[blocks[ci]]) continue;
                const int wx = lx - kRadius, wz = lz - kRadius;
                if (std::hypot(static_cast<double>(wx),
                               static_cast<double>(wz)) > kLavaBlocks)
                    continue;
                bool visible = true;
                for (int ay = y + 1; ay < 256; ++ay) {
                    const std::uint16_t aid =
                        blocks[(static_cast<std::size_t>(ay) * D + lz) *
                               W + lx];
                    if (aid == 0) continue;
                    if (lavaIds[aid]) continue; // pool depth is fine
                    if (waterIds[aid] ||
                        block::Blocks::fromRawId(aid).solid) {
                        visible = false;
                        break;
                    }
                }
                if (visible) { lavaOk = true; break; }
            }
        }
    }

    // ---- Iron chest verification ----
    if (mask == 0) return;
    const std::uint16_t chestId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:chest", {}));
    const std::uint16_t trappedId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:trapped_chest", {}));
    for (const auto& c : captured) {
        if (c.dimension != 0 || c.entry.table.empty()) continue;
        if (!(mask & chestTableMask(c.entry.table))) continue;
        // Only chests inside the near-spawn structure qualify — the
        // volume only reaches kRadius anyway.
        if (std::hypot(static_cast<double>(c.x),
                       static_cast<double>(c.z)) > kRadius)
            continue;
        const int lx = c.x + kRadius, lz = c.z + kRadius;
        if (lx < 0 || lz < 0 || lx >= W || lz >= D || c.y < 0 || c.y >= 256)
            continue;
        // The chest must have SURVIVED worldgen — a later structure or
        // feature may have overwritten the recorded position.
        const std::uint16_t id =
            blocks[(static_cast<std::size_t>(c.y) * D + lz) * W + lx];
        if (id != chestId && id != trappedId) continue;
        int iron = 0;
        for (const auto& drop :
             LootTables::rollSeeded(c.entry.table, c.entry.seed)) {
            if (drop.itemId == ironId) iron += drop.count;
        }
        if (iron >= 5) { chestOk = true; return; }
    }
}

// Village containing a smith house (weaponsmith / tool smith / armorer —
// Java has no "blacksmith" building; these are its smith variants) with
// at least one stamped piece within 64 blocks of spawn.
bool villageWithSmithNear(std::int64_t seed, SeedBiomes& biomes) {
    return spacedStartsNear(seed, biomes, kVillageScanChunks, 32, 8, 10387312,
        /*margin*/ 40.0,
        [](SeedBiomes& b, int sx, int sz) {
            return structure::isVillageBiomeName(
                b.at(sx * 16 + 8, sz * 16 + 8).name);
        },
        [&](int sx, int sz) {
            const int wx = sx * 16, wz = sz * 16;
            const std::string& biome =
                biomes.at(wx + 8, wz + 8).name;
            const auto plan = structure::VillageGenerator::planVillageStamp(
                seed, wx, wz, biome);
            bool hasSmith = false;
            bool anyPieceNear = false;
            for (const auto& stamp : plan) {
                const std::string file = stamp.templatePath.filename().string();
                if (file.find("weapon") != std::string::npos ||
                    file.find("tool_smith") != std::string::npos ||
                    file.find("armorer") != std::string::npos)
                    hasSmith = true;
                if (std::hypot(static_cast<double>(stamp.x),
                               static_cast<double>(stamp.z)) <= kNearBlocks)
                    anyPieceNear = true;
            }
            return hasSmith && anyPieceNear;
        });
}

// Stronghold start chunks within 500 blocks of spawn. Java reports the
// complex ~48 blocks into its start chunk (StructureManager offset).
bool strongholdNear(std::int64_t seed) {
    // startChunks() is cached per seed — fetch the 128 positions once
    // instead of isStartChunk()'s linear scan per candidate chunk
    // (~5000 chunks × 128 entries would dominate cheap-check cost).
    const auto& starts = structure::StrongholdGenerator::startChunks(seed);
    for (const auto& s : starts) {
        // Java reports the complex ~48 blocks into its start chunk
        // (StructureManager offset).
        if (std::hypot(s.x * 16.0 + 48.0, s.z * 16.0 + 48.0) <=
            kStrongholdBlocks + 25.0)
            return true;
    }
    return false;
}

// At least one lava pool within 80 blocks of spawn. Lava lakes come
// from the lava_lake configured feature — a ChanceDecorator roll plus
// the LakeFeature walk-down, both fully deterministic per chunk, and
// the feature always places the pool on the surface when it succeeds.
// feature::lavaLakePositions replicates just the decorator roll (same
// ChunkRandom sequence as generateVanillaFeatures), so this check is
// pure seed math — no block volume needed. The lake blob reaches ~20
// blocks past the decorator anchor, hence the margin.
bool lavaPoolNear(std::int64_t seed, const SeedBiomes& biomes) {
    // Chunks whose area intersects the 80-block disc (+20 for the lake
    // blob → reach 100): chunk cx covers x in [16cx, 16cx+15], so cx in
    // [-7, 6] reaches every anchor within ~116 blocks.
    constexpr int kChunkMin = -7, kChunkMax = 6;
    constexpr double kAnchorReach = kLavaBlocks + 20.0;
    for (int cx = kChunkMin; cx <= kChunkMax; ++cx) {
        for (int cz = kChunkMin; cz <= kChunkMax; ++cz) {
            const auto positions = world::gen::feature::lavaLakePositions(
                seed, cx, cz, biomes.at(cx * 16 + 8, cz * 16 + 8).name);
            for (const auto& pos : positions) {
                if (std::hypot(static_cast<double>(pos.getX()),
                               static_cast<double>(pos.getZ())) >
                    kAnchorReach)
                    continue;
                // The decorator's Y is random — anchors below the local
                // terrain surface generate fully buried lakes (Java does
                // this too; they're just invisible). Only anchors at or
                // just under the surface walk down onto open ground and
                // produce a visible pool.
                if (pos.getY() <
                    ChunkSerializer::terrainSurfaceY(
                        seed, pos.getX(), pos.getZ()) - 2)
                    continue;
                return true;
            }
        }
    }
    return false;
}

// Nether: fortress AND bastion remnant within 64 blocks of the Nether
// spawn area (origin). Both predicates are pure chunk hash checks.
bool netherStructuresNear(std::int64_t seed, bool& fortressOk,
                          bool& bastionOk) {
    fortressOk = bastionOk = false;
    for (int cx = -kNetherScanChunks; cx <= kNetherScanChunks; ++cx) {
        for (int cz = -kNetherScanChunks; cz <= kNetherScanChunks; ++cz) {
            if (!fortressOk &&
                structure::NetherFortressGenerator::isFortressStartChunk(
                    seed, cx, cz) &&
                // Fortress ~110 blocks long; reach margin ~56.
                chunkCenterDist(cx, cz) <= kNearBlocks + 56.0)
                fortressOk = true;
            if (!bastionOk &&
                structure::BastionRemnantGenerator::isStartChunk(
                    seed, cx, cz) &&
                // Bastion ~50-100 blocks wide; reach margin ~50.
                chunkCenterDist(cx, cz) <= kNearBlocks + 50.0)
                bastionOk = true;
            if (fortressOk && bastionOk) return true;
        }
    }
    return fortressOk && bastionOk;
}

} // namespace

bool SpeedrunSeedSearch::overworldSeedMatches(std::int64_t seed) {
    SeedBiomes biomes(seed);
    // Cheapest gates first — the temple/portal scans and the chest
    // volume generation only run for rare survivors.
    if (!villageWithSmithNear(seed, biomes) || !strongholdNear(seed) ||
        !lavaPoolNear(seed, biomes))
        return false;
    // Chest criterion: at least one of ruined portal / desert temple /
    // village within 64 blocks whose chest survives worldgen and rolls
    // more than 5 iron ingots for this seed.
    const int mask = (desertTempleNear(seed, biomes) ? kTempleChest : 0) |
                     (ruinedPortalNear(seed, biomes) ? kPortalChest : 0) |
                     kVillageChest; // smith village already confirmed near
    bool lavaOk = false, chestOk = false;
    nearVolumeChecks(seed, mask, lavaOk, chestOk);
    return lavaOk && chestOk;
}

bool SpeedrunSeedSearch::netherSeedMatches(std::int64_t seed) {
    bool fortressOk, bastionOk;
    return netherStructuresNear(seed, fortressOk, bastionOk);
}

SpeedrunSeedSearch::StageResult SpeedrunSeedSearch::probeStages(
        std::int64_t overworldSeed, std::int64_t netherSeed,
        bool expensive) {
    StageResult r;
    if (overworldSeed != 0) {
        SeedBiomes biomes(overworldSeed);
        r.desertTemple = desertTempleNear(overworldSeed, biomes);
        r.villageSmith = villageWithSmithNear(overworldSeed, biomes);
        r.ruinedPortal = ruinedPortalNear(overworldSeed, biomes);
        r.stronghold = strongholdNear(overworldSeed);
        if (expensive) {
            const int mask = (r.desertTemple ? kTempleChest : 0) |
                             (r.ruinedPortal ? kPortalChest : 0) |
                             (r.villageSmith ? kVillageChest : 0);
            nearVolumeChecks(overworldSeed, mask, r.lavaPool, r.ironChest);
        }
    }
    bool fortressOk = false, bastionOk = false;
    netherStructuresNear(netherSeed, fortressOk, bastionOk);
    r.fortress = fortressOk;
    r.bastion = bastionOk;
    return r;
}

bool SpeedrunSeedSearch::find(SpeedrunSeedResult& out,
                              const ProgressFn& progress,
                              const CancelFn& cancel) {
    // Terrain/structure queries honour the active worldgen settings —
    // force the default overworld generator so leftover flat/buffet/
    // debug settings from a previous world can't corrupt the search.
    const WorldGenSettings previous = activeWorldGenSettings();
    setActiveWorldGenSettings(WorldGenSettings{});

    std::atomic<bool> stop{false};
    std::atomic<std::int64_t> tried{0};
    std::mutex resultMutex;
    bool found = false;
    const auto cancelled = [&cancel, &stop]() {
        return stop.load(std::memory_order_relaxed) ||
               (cancel && cancel());
    };

    // Cheap predicates (biome samplers, village plans, chunk-hash
    // structure checks) are thread-safe and dominate per-candidate
    // cost, so fan out across cores. The two block-volume scans
    // serialize internally on g_volumeScanMutex (shared ChestLoot
    // registry), which is fine — they only run for rare survivors.
    unsigned hw = std::thread::hardware_concurrency();
    const int workers = static_cast<int>(std::max(1u, std::min(8u, hw)));

    auto worker = [&]() {
        std::random_device rd;
        std::mt19937_64 rng(
            (static_cast<std::uint64_t>(rd()) << 32) ^ rd() ^
            static_cast<std::uint64_t>(
                std::chrono::steady_clock::now().time_since_epoch().count()) ^
            static_cast<std::uint64_t>(
                std::hash<std::thread::id>{}(std::this_thread::get_id())));
        while (!cancelled()) {
            const std::int64_t overworld = static_cast<std::int64_t>(rng());
            const std::int64_t t = ++tried;
            if ((t & 0x3FF) == 0) {
                if (progress) progress(t);
                // Safe now: layeredBiomes() returns shared_ptr, so
                // evicting can't dangle in-flight samplers.
                gen::clearLayeredBiomeCache();
            }
            if (!overworldSeedMatches(overworld)) continue;

            // Overworld matched — Nether candidates are pure hash
            // checks, so scan them inline until one satisfies both.
            std::optional<std::int64_t> netherSeed;
            while (!cancelled() && !netherSeed) {
                const std::int64_t candidate = static_cast<std::int64_t>(rng());
                if (netherSeedMatches(candidate)) netherSeed = candidate;
            }
            if (!netherSeed) break;

            {
                std::lock_guard<std::mutex> lock(resultMutex);
                if (!found) {
                    out.overworldSeed = overworld;
                    out.netherSeed = *netherSeed;
                    found = true;
                }
            }
            stop.store(true, std::memory_order_relaxed);
            break;
        }
    };

    {
        std::vector<std::thread> threads;
        threads.reserve(static_cast<std::size_t>(workers));
        for (int i = 0; i < workers; ++i) threads.emplace_back(worker);
        for (auto& th : threads) th.join();
    }
    if (progress) progress(tried.load());
    // ironChestNear()/lavaPoolNear() leave the last probed seed's chest
    // records in the global registry — drop them so a later world
    // can't inherit loot tables/seeds for positions it never generated.
    ChestLoot::clear();
    gen::clearLayeredBiomeCache();
    setActiveWorldGenSettings(previous);
    return found;
}

} // namespace world
