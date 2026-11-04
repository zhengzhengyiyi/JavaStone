#pragma once

#include "world/structure/PoolStructurePiece.h"
#include "world/structure/StructurePieceType.h"
#include "world/gen/feature/VillageFeatureConfig.h"
#include "world/gen/ChunkRandom.h"
#include "world/gen/chunk/ChunkGenerator.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

struct StructureContext;
class StructureManager;
class IWorld;

class VillageGenerator {
public:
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
