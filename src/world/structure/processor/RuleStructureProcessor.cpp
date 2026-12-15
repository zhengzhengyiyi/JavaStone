#include "world/structure/processor/RuleStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "world/structure/processor/CollisionView.h"
#include "block/BlockState.h"

#include <cstdint>
#include <random>

namespace world::structure {
namespace processor {

namespace {

// Java MathHelper.hashCode(Vec3i) -> hashCode(x, y, z): 64-bit
// wraparound arithmetic, arithmetic >>16 at the end.
std::int64_t javaBlockPosHash(int x, int y, int z) {
    // (long)(x * 3129871): int multiply wraps at 32 bits, then sign-extends.
    std::int64_t l = static_cast<std::int64_t>(
        static_cast<std::int32_t>(x * 3129871)) ^
        (static_cast<std::int64_t>(z) * 116129781LL) ^
        static_cast<std::int64_t>(y);
    // l = l*l*42317861 + l*11 — unsigned math replicates Java's
    // mod-2^64 long wraparound exactly.
    std::uint64_t u = static_cast<std::uint64_t>(l);
    u = u * u * 42317861ULL + u * 11ULL;
    return static_cast<std::int64_t>(u) >> 16;
}

} // namespace

RuleStructureProcessor::RuleStructureProcessor(
    const std::vector<std::shared_ptr<StructureProcessorRule>>& rules)
    : rules(rules) {}

std::shared_ptr<StructureBlockInfo> RuleStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java: Random seeded by MathHelper.hashCode(info2.pos); the
    // location predicate sees the live world block at info2.pos.
    std::mt19937 random(static_cast<std::uint32_t>(javaBlockPosHash(
        structureBlockInfo2.pos.getX(), structureBlockInfo2.pos.getY(),
        structureBlockInfo2.pos.getZ())));
    const block::BlockState locationState =
        world ? world->getBlockState(structureBlockInfo2.pos)
              : block::BlockState();
    for (const auto& rule : rules) {
        if (!rule->test(structureBlockInfo2.state, locationState,
                        structureBlockInfo.pos, structureBlockInfo2.pos,
                        pos2, random)) {
            continue;
        }
        return std::make_shared<StructureBlockInfo>(
            structureBlockInfo2.pos, rule->getOutputState(), rule->getTag());
    }
    return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
}

std::shared_ptr<StructureProcessorType> RuleStructureProcessor::getType() {
    return StructureProcessorTypes::RULE;
}

} // namespace processor
} // namespace world::structure
