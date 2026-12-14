#include "server/command/LocateCommand.h"
#include "block/Blocks.h"
#include "world/ChunkSerializer.h"
#include "world/gen/BiomeRegistry.h"
#include "world/gen/feature/VanillaFeatures.h"
#include "world/structure/StructureRegistry.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <sstream>
#include <unordered_set>

namespace server::command {
namespace {

// Verifies a predicted lake actually materialised as VISIBLE fluid in
// the real chunk volume. The decorator anchor only says an attempt was
// rolled — LakeFeature can still fail its wall validation, and the
// blob sits ~+8,+8 from the anchor, so we generate the 2x2-chunk
// column covering it and look for fluid cells near the anchor whose
// column above is clear (no solid; for lava also no water — an
// underwater pool isn't visible). Returns the visible cells' centroid
// plus the surface Y, or nullopt when nothing visible generated.
struct VerifiedLake {
    int x = 0, y = 0, z = 0;
};

std::optional<VerifiedLake> verifyLake(std::int64_t seed, int chunkX,
        int chunkZ, const Math::BlockPos& anchor, int surfY,
        const std::string& fluidName) {
    const int originX = chunkX * 16, originZ = chunkZ * 16;
    constexpr int W = 32, D = 32, H = 256;
    static thread_local std::vector<std::uint16_t> volume;
    world::ChunkSerializer::generateBlockVolumeInto(
        seed, originX, originZ, W, D, 0, H, volume);
    const auto& blocks = volume;

    // Fluid/solid lookup tables — name compares are too slow per cell.
    // allStateIds() dedupes by name and misses state-variant ids the
    // world actually stores (e.g. lava id 94) — iterate every registry
    // entry instead so every state of the fluid is covered.
    static const std::unordered_set<std::uint16_t> fluidIds = [] {
        std::unordered_set<std::uint16_t> s;
        for (const auto& def : block::Blocks::all())
            if (def.name == "minecraft:lava" || def.name == "minecraft:water")
                s.insert(static_cast<std::uint16_t>(def.id));
        return s;
    }();
    static const std::unordered_set<std::uint16_t> lavaIds = [] {
        std::unordered_set<std::uint16_t> s;
        for (const auto& def : block::Blocks::all())
            if (def.name == "minecraft:lava")
                s.insert(static_cast<std::uint16_t>(def.id));
        return s;
    }();
    static const std::unordered_set<std::uint16_t> waterIds = [] {
        std::unordered_set<std::uint16_t> s;
        for (const auto& def : block::Blocks::all())
            if (def.name == "minecraft:water")
                s.insert(static_cast<std::uint16_t>(def.id));
        return s;
    }();
    const bool isLava = fluidName == "lava_lake";
    const auto& wantIds = isLava ? lavaIds : waterIds;

    // The blob box spans anchor..anchor+15 in +x/+z, lava sits a few
    // blocks under the surface — window covers it with margin.
    const int minX = anchor.getX() - 2, maxX = anchor.getX() + 18;
    const int minZ = anchor.getZ() - 2, maxZ = anchor.getZ() + 18;
    const int minY = surfY - 20, maxY = surfY + 5;
    long long sumX = 0, sumZ = 0;
    int count = 0;
    for (int y = std::max(0, minY); y <= std::min(H - 1, maxY); ++y) {
        for (int lz = 0; lz < D; ++lz) {
            for (int lx = 0; lx < W; ++lx) {
                const std::uint16_t id =
                    blocks[(static_cast<std::size_t>(y) * D + lz) * W + lx];
                if (!wantIds.count(id)) continue;
                const int wx = originX + lx, wz = originZ + lz;
                if (wx < minX || wx > maxX || wz < minZ || wz > maxZ)
                    continue;
                if (y < minY || y > maxY) continue;
                // Visible? Scan the column above: solid always blocks;
                // water blocks lava (underwater pool) but not a water
                // lake (its own surface is water anyway — deeper cells
                // just won't qualify, the top cells will).
                bool visible = true;
                for (int ay = y + 1; ay <= std::min(H - 1, surfY + 5);
                     ++ay) {
                    const std::uint16_t aid = blocks[
                        (static_cast<std::size_t>(ay) * D + lz) * W + lx];
                    if (aid == 0 || fluidIds.count(aid)) {
                        if (isLava && waterIds.count(aid)) {
                            visible = false;
                            break;
                        }
                        continue;
                    }
                    if (block::Blocks::fromRawId(aid).solid) {
                        visible = false;
                        break;
                    }
                }
                if (!visible) continue;
                sumX += wx;
                sumZ += wz;
                ++count;
            }
        }
    }
    if (count == 0) return std::nullopt;
    VerifiedLake v;
    v.x = static_cast<int>(sumX / count);
    v.z = static_cast<int>(sumZ / count);
    v.y = surfY;
    return v;
}

std::string javaStructureName(const std::string& registryName) {
    if (registryName == "buried_treasure") return "Buried_Treasure";
    if (registryName == "desert_pyramid") return "Desert_Pyramid";
    if (registryName == "jungle_pyramid") return "Jungle_Pyramid";
    if (registryName == "swamp_hut") return "Swamp_Hut";
    if (registryName == "mineshaft") return "Mineshaft";
    if (registryName == "pillager_outpost") return "Pillager_Outpost";
    if (registryName == "fortress") return "Fortress";
    if (registryName == "stronghold") return "Stronghold";
    if (registryName == "ocean_ruin") return "Ocean_Ruin";
    if (registryName == "igloo") return "Igloo";
    if (registryName == "monument") return "Monument";
    if (registryName == "end_city") return "EndCity";
    if (registryName == "mansion") return "Mansion";
    if (registryName == "shipwreck") return "Shipwreck";
    if (registryName == "ruined_portal") return "Ruined_Portal";
    if (registryName == "nether_fossil") return "Nether_Fossil";
    if (registryName == "village") return "Village";
    return registryName;
}

} // namespace

CommandResult LocateCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /locate <structure>"};
    }
    if (!source.biomeAt) return {false, "Cannot locate structures without a biome source."};

    // Java ServerWorld.locateStructure is called with radius 100 chunks.
    const auto located = world::structure::StructureManager::locateStructure(
        arguments.front(), source.worldSeed, source.x, source.z, 100, source.biomeAt);
    if (!located) {
        return {false, "Could not find the structure"};
    }

    const int dx = located->x - source.x;
    const int dz = located->z - source.z;
    const int distance = static_cast<int>(std::sqrt(static_cast<double>(dx) * dx +
                                                    static_cast<double>(dz) * dz));
    std::ostringstream message;
        message << "The nearest " << javaStructureName(located->name) << " is at [" << located->x << ", ~, "
            << located->z << "] (" << distance << " blocks away)";
    return {true, message.str()};
}

CommandResult LocateCommand::executeBiome(const CommandSource& source,
                                          const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /locatebiome <biome>"};
    }
    if (!source.biomeAt) return {false, "Cannot locate biomes without a biome source."};

    std::string target = arguments.front();
    if (target.rfind("minecraft:", 0) == 0) target.erase(0, 10);

    // Java LocateBiomeCommand validates the id against Registry.BIOME.
    const bool known = std::any_of(world::gen::BiomeRegistry::all().begin(),
                                   world::gen::BiomeRegistry::all().end(),
                                   [&](const world::gen::BiomeDefinition& b) {
                                       return b.name == target;
                                   });
    if (!known) {
        return {false, "Invalid biome '" + arguments.front() + "'"};
    }

    // Java BiomeSource.locateBiome(x, y, z, 6400, 8, ..., firstHit):
    // block coords are shifted to 4-block "quart" cells, the radius is
    // 6400>>2 = 1600 cells, and only the perimeter of each square ring
    // (step 8 cells = 32 blocks) is sampled. The first match on the
    // innermost ring wins.
    const int cellX = source.x >> 2;
    const int cellZ = source.z >> 2;
    constexpr int kRadiusCells = 6400 >> 2;  // 1600
    constexpr int kStep = 8;                 // 8 quart cells = 32 blocks

    for (int p = 0; p <= kRadiusCells; p += kStep) {
        for (int q = -p; q <= p; q += kStep) {
            for (int r = -p; r <= p; r += kStep) {
                // bl=true in Java: only the ring perimeter is tested.
                if (std::abs(q) != p && std::abs(r) != p) continue;
                const int wx = (cellX + r) * 4;
                const int wz = (cellZ + q) * 4;
                if (source.biomeAt(wx, wz).name != target) continue;

                const int dx = wx - source.x;
                const int dz = wz - source.z;
                const int distance = static_cast<int>(std::sqrt(
                    static_cast<double>(dx) * dx + static_cast<double>(dz) * dz));
                std::ostringstream message;
                message << "The nearest " << target << " is at [" << wx << ", ~, "
                        << wz << "] (" << distance << " blocks away)";
                return {true, message.str()};
            }
        }
    }
    return {false, "Could not find any biomes of type " + target};
}

CommandResult LocateCommand::executeFeature(const CommandSource& source,
                                            const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /locatefeature <feature>"};
    }
    if (!source.biomeAt) {
        return {false, "Cannot locate features without a biome source."};
    }

    // Feature names map to the vanilla decorator registry names used by
    // the biome feature tables.
    std::string decoratorName;
    std::string displayName;
    if (arguments.front() == "lava_lake" || arguments.front() == "lava_pool") {
        decoratorName = "lava_lake";
        displayName = "lava lake";
    } else if (arguments.front() == "water_lake") {
        decoratorName = "water_lake";
        displayName = "water lake";
    } else {
        return {false, "Unknown feature '" + arguments.front() +
                       "' (expected lava_lake or water_lake)"};
    }

    // Scan chunk rings outward from the player — the decorator roll is
    // deterministic per chunk, so the first ring containing a position
    // holds the nearest feature. 160 chunks (~2560 blocks) is far past
    // the expected spacing for these ~4%-per-chunk features.
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };
    const int pcx = floorDiv(source.x, 16);
    const int pcz = floorDiv(source.z, 16);
    constexpr int kMaxRing = 160;
    // verifyLake generates a real chunk volume per candidate — cap the
    // total so a lake-less area can't freeze the server thread. Each
    // verify is ~20-50ms, so 32 stays under ~1.5s worst case.
    int verifiesLeft = 32;
    for (int ring = 0; ring <= kMaxRing && verifiesLeft > 0; ++ring) {
        // Collect this ring's surface candidates, nearest anchor first.
        struct Candidate {
            Math::BlockPos pos;
            int surf;
            int dist;
        };
        std::vector<Candidate> candidates;
        for (int dx = -ring; dx <= ring; ++dx) {
            for (int dz = -ring; dz <= ring; ++dz) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
                const int cx = pcx + dx, cz = pcz + dz;
                const auto& biome =
                    source.biomeAt(cx * 16 + 8, cz * 16 + 8);
                const auto positions =
                    world::gen::feature::decoratedFeaturePositions(
                        source.worldSeed, cx, cz, biome.name, decoratorName);
                for (const auto& pos : positions) {
                    // Anchors below the terrain surface produce buried
                    // (invisible) lakes — skip them cheaply before
                    // paying for a verification volume.
                    const int surf =
                        world::ChunkSerializer::terrainSurfaceY(
                            source.worldSeed, pos.getX(), pos.getZ());
                    if (pos.getY() < surf - 2) continue;
                    const int adx = pos.getX() - source.x;
                    const int adz = pos.getZ() - source.z;
                    candidates.push_back(
                        {pos, surf,
                         static_cast<int>(std::sqrt(
                             static_cast<double>(adx) * adx +
                             static_cast<double>(adz) * adz))});
                }
            }
        }
        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& a, const Candidate& b) {
                      return a.dist < b.dist;
                  });
        // Verify nearest-first; the first ring yielding a verified lake
        // holds the nearest one. Failed candidates just cost a volume.
        for (const auto& cand : candidates) {
            if (verifiesLeft <= 0) break;
            --verifiesLeft;
            const auto lake = verifyLake(
                source.worldSeed,
                floorDiv(cand.pos.getX(), 16),
                floorDiv(cand.pos.getZ(), 16),
                cand.pos, cand.surf, decoratorName);
            if (!lake) continue;
            const int pdx = lake->x - source.x;
            const int pdz = lake->z - source.z;
            const int d = static_cast<int>(std::sqrt(
                static_cast<double>(pdx) * pdx +
                static_cast<double>(pdz) * pdz));
            std::ostringstream message;
            message << "The nearest " << displayName << " is at ["
                    << lake->x << ", " << lake->y << ", " << lake->z
                    << "] (" << d << " blocks away)";
            return {true, message.str()};
        }
    }
    return {false, "Could not find any " + displayName};
}

std::vector<std::string> LocateCommand::suggestBiome(const std::string& command,
                                                     int /*cursorPos*/,
                                                     const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        std::vector<std::string> suggestions;
        suggestions.reserve(world::gen::BiomeRegistry::all().size());
        for (const auto& biome : world::gen::BiomeRegistry::all()) {
            suggestions.push_back("/locatebiome " + biome.name);
        }
        return suggestions;
    }
    return {};
}

std::vector<std::string> LocateCommand::suggestFeature(
        const std::string& command, int /*cursorPos*/,
        const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        return {"/locatefeature lava_lake", "/locatefeature water_lake"};
    }
    return {};
}

std::vector<std::string> LocateCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        std::vector<std::string> suggestions;
        suggestions.reserve(world::structure::StructureRegistry::REGISTRY.getAllStructureNames().size());
        for (const auto& name : world::structure::StructureRegistry::REGISTRY.getAllStructureNames()) {
            suggestions.push_back("/locate " + name);
        }
        return suggestions;
    }
    return {};
}

} // namespace server::command
