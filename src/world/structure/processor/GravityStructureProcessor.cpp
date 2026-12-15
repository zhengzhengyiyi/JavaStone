#include "world/structure/processor/GravityStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "world/structure/processor/CollisionView.h"

namespace world::structure {
namespace processor {

std::shared_ptr<StructureBlockInfo> GravityStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java: on a live world the *_WG heightmap types resolve to their
    // runtime equivalents before querying getTopY.
    world::Heightmap::Type type = heightmap;
    if (world && world->isServerWorld()) {
        if (type == world::Heightmap::Type::WORLD_SURFACE_WG)
            type = world::Heightmap::Type::WORLD_SURFACE;
        else if (type == world::Heightmap::Type::OCEAN_FLOOR_WG)
            type = world::Heightmap::Type::OCEAN_FLOOR;
    }
    const int topY = world
        ? world->getTopY(type, structureBlockInfo2.pos.getX(),
                         structureBlockInfo2.pos.getZ())
        : 0;
    // Java: newY = topY + offset + ORIGINAL template pos Y (not the
    // transformed pos) — verbatim quirk.
    const int newY = topY + offset + structureBlockInfo.pos.getY();
    return std::make_shared<StructureBlockInfo>(
        Math::BlockPos(structureBlockInfo2.pos.getX(), newY,
                       structureBlockInfo2.pos.getZ()),
        structureBlockInfo2.state, structureBlockInfo2.tag);
}

std::shared_ptr<StructureProcessorType> GravityStructureProcessor::getType() {
    return StructureProcessorTypes::GRAVITY;
}

} // namespace processor
} // namespace world::structure
