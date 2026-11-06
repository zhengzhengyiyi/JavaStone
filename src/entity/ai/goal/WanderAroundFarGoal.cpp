#include "entity/ai/goal/WanderAroundFarGoal.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"
#include "entity/ai/TargetFinder.h"

#include <cmath>

namespace entity::ai {
namespace {

bool standingInWater(PassiveAnimalEntity& mob, const AiContext& context) {
    if (!context.getBlockId) return false;
    const int bx = static_cast<int>(std::floor(mob.getX()));
    const int by = static_cast<int>(std::floor(mob.getY()));
    const int bz = static_cast<int>(std::floor(mob.getZ()));
    const std::uint16_t water = static_cast<std::uint16_t>(block::BlockId::WATER);
    return context.getBlockId(bx, by, bz) == water ||
           context.getBlockId(bx, by - 1, bz) == water;
}

} // namespace

WanderAroundFarGoal::WanderAroundFarGoal(PassiveAnimalEntity& mob, double speed, float probability)
    : WanderAroundGoal(mob, speed), probability_(probability) {}

std::optional<Math::Vec3d> WanderAroundFarGoal::getWanderTarget() {
    if (!context_) return std::nullopt;
    if (standingInWater(mob_, *context_)) {
        if (auto target = findGroundTarget(mob_, *context_, 15, 7)) return target;
        return WanderAroundGoal::getWanderTarget();
    }
    if (mob_.nextFloat() >= probability_) {
        return findGroundTarget(mob_, *context_, 10, 7);
    }
    return WanderAroundGoal::getWanderTarget();
}

} // namespace entity::ai
