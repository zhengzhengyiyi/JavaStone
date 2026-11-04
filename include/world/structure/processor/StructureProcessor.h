#pragma once

#include "world/structure/Structure.h"
#include "world/structure/StructurePlacementData.h"
#include "util/math/BlockPos.h"
#include "world/structure/processor/StructureProcessorType.h"

#include <memory>

namespace world::structure {
namespace processor {

class StructureProcessorType;
class CollisionView;

class StructureProcessor {
public:
    virtual ~StructureProcessor() = default;

    virtual std::shared_ptr<StructureBlockInfo> process(CollisionView* var1,
                                                        const Math::BlockPos& var2,
                                                        const StructureBlockInfo& var3,
                                                        const StructureBlockInfo& var4,
                                                        StructurePlacementData& var5) = 0;

    virtual std::shared_ptr<StructureProcessorType> getType() = 0;
};

} // namespace processor
} // namespace world::structure
