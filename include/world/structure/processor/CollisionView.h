#pragma once

#include "block/BlockState.h"
#include "util/math/BlockPos.h"
#include "world/Heightmap.h"

namespace world::structure {
namespace processor {

// Read-only world view passed to StructureProcessor::process — the
// analogue of Java's WorldView. Only the members structure processors
// actually query are exposed.
class CollisionView {
public:
    virtual ~CollisionView() = default;

    // Java WorldView.getBlockState(pos).
    virtual block::BlockState getBlockState(const Math::BlockPos& pos) const = 0;

    // Java WorldView.getTopY(heightmapType, x, z).
    virtual int getTopY(world::Heightmap::Type type, int x, int z) const = 0;

    // Java's `worldView instanceof ServerWorld` check: live worlds map
    // the *_WG heightmap types to their runtime equivalents.
    virtual bool isServerWorld() const = 0;
};

} // namespace processor
} // namespace world::structure
