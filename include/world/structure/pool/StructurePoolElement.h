#pragma once

#include "world/structure/Structure.h"
#include "world/structure/pool/StructurePool.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

class StructureManager;
class IWorld;

namespace pool {

class StructurePoolElementType;

class StructurePoolElement : public std::enable_shared_from_this<StructurePoolElement> {
private:
    std::shared_ptr<StructurePool::Projection> projection;

public:
    explicit StructurePoolElement(std::shared_ptr<StructurePool::Projection> projection);
    virtual ~StructurePoolElement() = default;

    virtual std::vector<StructureBlockInfo> getStructureBlockInfos(StructureManager* var1,
                                                                   const Math::BlockPos& var2,
                                                                   util::BlockRotation var3,
                                                                   std::mt19937& var4) = 0;

    virtual Math::BlockBox getBoundingBox(StructureManager* var1,
                                          const Math::BlockPos& var2,
                                          util::BlockRotation var3) = 0;

    virtual bool generate(StructureManager* var1, IWorld* var2, const Math::BlockPos& var3,
                         util::BlockRotation var4, const Math::BlockBox& var5, std::mt19937& var6) = 0;

    virtual std::shared_ptr<StructurePoolElementType> getType() = 0;

    virtual void method_16756(IWorld* iWorld, const StructureBlockInfo& structureBlockInfo,
                             const Math::BlockPos& blockPos, util::BlockRotation blockRotation,
                             std::mt19937& random, const Math::BlockBox& blockBox);

    std::shared_ptr<StructurePoolElement> setProjection(std::shared_ptr<StructurePool::Projection> projection);
    std::shared_ptr<StructurePool::Projection> getProjection() const;
    virtual int method_19308() { return 1; }
};

} // namespace pool
} // namespace world::structure
