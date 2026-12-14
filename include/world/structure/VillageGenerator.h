#pragma once

#include "world/structure/PoolStructurePiece.h"
#include "world/structure/StructurePieceType.h"
#include "world/gen/feature/VillageFeatureConfig.h"
#include "world/gen/ChunkRandom.h"
#include "world/gen/chunk/ChunkGenerator.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"

#include <filesystem>
#include <string_view>
#include <vector>
#include <memory>
#include <random>

namespace world::structure {

struct StructureContext;
class StructureManager;
class IWorld;

// Java VillageGenerator's biome whitelist (plains/desert/savanna/taiga/
// snowy variants). Shared with villager/golem spawn generation.
bool isVillageBiomeName(std::string_view biome);

class VillageGenerator {
public:
    // One stamped template in a village layout — position/rotation are
    // final; y is terrain height + 1 (groundY semantics).
    struct VillageStamp {
        std::filesystem::path templatePath;
        int x = 0, y = 0, z = 0;
        int rotation = 0;
    };

    // Deterministic layout plan for one village start — every RNG draw
    // generate() makes, minus the block writes. Shared with the
    // speedrun-seed search, which inspects house template names (e.g.
    // weaponsmith) without generating terrain.
    static std::vector<VillageStamp> planVillageStamp(
        std::int64_t worldSeed, int startWorldX, int startWorldZ,
        const std::string& biomeName);

    static void generate(StructureContext& context);

    static void addPieces(gen::chunk::ChunkGenerator* chunkGenerator, StructureManager* structureManager,
                         const Math::BlockPos& pos, std::vector<std::shared_ptr<StructurePiece>>& pieces,
                         gen::ChunkRandom* random, gen::feature::VillageFeatureConfig* config);

    class Piece : public PoolStructurePiece {
    public:
        Piece(StructureManager* structureManager, std::shared_ptr<pool::StructurePoolElement> structurePoolElement,
              const Math::BlockPos& blockPos, int i, util::BlockRotation blockRotation,
              const Math::BlockBox& blockBox);
        Piece(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
    };
};

} // namespace world::structure
