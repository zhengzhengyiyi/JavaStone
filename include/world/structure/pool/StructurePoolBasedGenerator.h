#pragma once

#include "world/structure/pool/StructurePoolRegistry.h"
#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/StructurePiece.h"
#include "world/gen/chunk/ChunkGenerator.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"

#include <vector>
#include <memory>
#include <functional>
#include <random>

namespace world::structure {

class PoolStructurePiece;
class StructureManager;

namespace pool {

class StructurePoolBasedGenerator {
public:
    static StructurePoolRegistry REGISTRY;

    using PieceFactory = std::function<std::shared_ptr<world::structure::PoolStructurePiece>(
        world::structure::StructureManager* structureManager,
        std::shared_ptr<pool::StructurePoolElement> poolElement,
        const Math::BlockPos& pos,
        int groundLevelDelta,
        util::BlockRotation rotation,
        const Math::BlockBox& blockBox
    )>;

    static void addPieces(const std::string& startPoolId, int size, PieceFactory pieceFactory,
                        gen::chunk::ChunkGenerator* chunkGenerator, world::structure::StructureManager* structureManager,
                        const Math::BlockPos& pos, std::vector<std::shared_ptr<world::structure::StructurePiece>>& pieces,
                        std::mt19937& random);

    static void initialize();
};

} // namespace pool
} // namespace world::structure
