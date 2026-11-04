#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/structure/pool/EmptyPoolElement.h"
#include "world/structure/pool/StructurePool.h"
#include "world/structure/pool/JigsawJunction.h"
#include "world/structure/StructureManager.h"
#include "world/structure/StructurePiece.h"
#include "world/structure/PoolStructurePiece.h"
#include "world/structure/JigsawData.h"
#include "block/JigsawBlock.h"
#include "util/BlockRotation.h"
#include "util/math/Direction.h"
#include <algorithm>
#include <queue>
#include <unordered_set>

namespace world::structure {
namespace pool {

StructurePoolRegistry StructurePoolBasedGenerator::REGISTRY;

void StructurePoolBasedGenerator::initialize() {
    REGISTRY.add(StructurePool::EMPTY);
    REGISTRY.add(StructurePool::INVALID);
}

namespace {

util::math::Direction getOpposite(util::math::Direction facing) {
    switch (facing) {
        case util::math::Direction::DOWN: return util::math::Direction::UP;
        case util::math::Direction::UP: return util::math::Direction::DOWN;
        case util::math::Direction::NORTH: return util::math::Direction::SOUTH;
        case util::math::Direction::SOUTH: return util::math::Direction::NORTH;
        case util::math::Direction::WEST: return util::math::Direction::EAST;
        case util::math::Direction::EAST: return util::math::Direction::WEST;
        default: return facing;
    }
}

Math::BlockPos shift(Math::BlockPos pos, util::math::Direction facing, int distance) {
    switch (facing) {
        case util::math::Direction::DOWN: return Math::BlockPos(pos.getX(), pos.getY() - distance, pos.getZ());
        case util::math::Direction::UP: return Math::BlockPos(pos.getX(), pos.getY() + distance, pos.getZ());
        case util::math::Direction::NORTH: return Math::BlockPos(pos.getX(), pos.getY(), pos.getZ() - distance);
        case util::math::Direction::SOUTH: return Math::BlockPos(pos.getX(), pos.getY(), pos.getZ() + distance);
        case util::math::Direction::WEST: return Math::BlockPos(pos.getX() - distance, pos.getY(), pos.getZ());
        case util::math::Direction::EAST: return Math::BlockPos(pos.getX() + distance, pos.getY(), pos.getZ());
        default: return pos;
    }
}

bool canConnect(std::shared_ptr<JigsawData> jigsaw, std::shared_ptr<JigsawData> otherJigsaw) {
    // Check if jigsaw blocks can connect
    if (jigsaw->targetName != otherJigsaw->name) return false;
    if (jigsaw->targetPool->toString() != otherJigsaw->pool->toString()) return false;
    return true;
}

} // namespace

void StructurePoolBasedGenerator::addPieces(const std::string& startPoolId, int size, PieceFactory pieceFactory,
                                           gen::chunk::ChunkGenerator* chunkGenerator, world::structure::StructureManager* structureManager,
                                           const Math::BlockPos& pos, std::vector<std::shared_ptr<world::structure::StructurePiece>>& pieces,
                                           std::mt19937& random) {
    auto startPool = REGISTRY.get(startPoolId);
    if (!startPool || startPool == StructurePool::INVALID) return;

    // Get a random element from the start pool
    auto startElement = startPool->getRandomElement(random);
    if (!startElement) return;

    // Create the initial piece
    Math::BlockBox startBox;
    startBox.minX = pos.getX();
    startBox.minY = pos.getY();
    startBox.minZ = pos.getZ();
    startBox.maxX = pos.getX();
    startBox.maxY = pos.getY();
    startBox.maxZ = pos.getZ();
    auto startPiece = pieceFactory(structureManager, startElement, pos, 0, util::BlockRotation::NONE, startBox);
    if (!startPiece) return;

    pieces.push_back(startPiece);

    // Queue for BFS expansion
    std::queue<std::shared_ptr<PoolStructurePiece>> pieceQueue;
    pieceQueue.push(std::dynamic_pointer_cast<PoolStructurePiece>(startPiece));

    // Track used junctions to prevent overlaps
    std::unordered_set<int> usedJunctions;

    int piecesAdded = 1;
    while (!pieceQueue.empty() && piecesAdded < size) {
        auto currentPiece = pieceQueue.front();
        pieceQueue.pop();

        // Get structure block infos (jigsaw blocks)
        auto blockInfos = currentPiece->getPoolElement()->getStructureBlockInfos(structureManager, 
                                                                            //  currentPiece->boundingBox, // Use boundingBox as position
                                                                            Math::BlockPos(currentPiece->boundingBox.minX, 
                                                                                            currentPiece->boundingBox.minY, 
                                                                                            currentPiece->boundingBox.minZ),
                                                                             currentPiece->getRotation(),
                                                                             random);

        // Try to connect each jigsaw block
        for (const auto& blockInfo : blockInfos) {
            if (!blockInfo.tag) continue; // Only jigsaw blocks have NBT tags

            auto jigsaw = JigsawData::fromNBT(blockInfo.tag);
            if (!jigsaw) continue;

            // Get the target pool
            auto targetPool = REGISTRY.get(jigsaw->targetPool->toString());
            if (!targetPool || targetPool == StructurePool::INVALID) continue;

            // Try to find a matching element
            for (int attempt = 0; attempt < 5; ++attempt) {
                auto targetElement = targetPool->getRandomElement(random);
                if (!targetElement) continue;

                // Get target block infos
                auto targetBlockInfos = targetElement->getStructureBlockInfos(structureManager,
                                                                               blockInfo.pos,
                                                                               util::BlockRotation::NONE,
                                                                               random);

                // Find matching jigsaw in target
                for (const auto& targetBlockInfo : targetBlockInfos) {
                    if (!targetBlockInfo.tag) continue;

                    auto targetJigsaw = JigsawData::fromNBT(targetBlockInfo.tag);
                    if (!targetJigsaw) continue;

                    // Check if they can connect
                    if (!canConnect(jigsaw, targetJigsaw)) continue;

                    // Calculate junction
                    auto junction = pool::JigsawJunction(blockInfo.pos.getX(), blockInfo.pos.getY(), blockInfo.pos.getZ(),
                                                  jigsaw->facing,
                                                  targetBlockInfo.pos.getX(), targetBlockInfo.pos.getY(), targetBlockInfo.pos.getZ());

                    // Check if junction is already used
                    int junctionHash = junction.hashCode();
                    if (usedJunctions.find(junctionHash) != usedJunctions.end()) continue;

                    // Calculate new piece position
                    util::math::Direction opposite = getOpposite(jigsaw->facing);
                    Math::BlockPos newPos = shift(blockInfo.pos, opposite, 1);

                    // Create new piece
                    Math::BlockBox newBox;
                    newBox.minX = newPos.getX();
                    newBox.minY = newPos.getY();
                    newBox.minZ = newPos.getZ();
                    newBox.maxX = newPos.getX();
                    newBox.maxY = newPos.getY();
                    newBox.maxZ = newPos.getZ();
                    auto newPiece = pieceFactory(structureManager, targetElement, newPos,
                                                  0, util::BlockRotation::NONE, newBox);
                    if (!newPiece) continue;

                    pieces.push_back(newPiece);
                    pieceQueue.push(std::dynamic_pointer_cast<PoolStructurePiece>(newPiece));
                    usedJunctions.insert(junctionHash);
                    piecesAdded++;

                    if (piecesAdded >= size) break;
                }

                if (piecesAdded >= size) break;
            }

            if (piecesAdded >= size) break;
        }
    }
}

} // namespace pool
} // namespace world::structure
