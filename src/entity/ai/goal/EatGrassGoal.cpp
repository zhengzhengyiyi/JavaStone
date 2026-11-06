#include "entity/ai/goal/EatGrassGoal.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"

#include <algorithm>
#include <cmath>

namespace entity::ai {
namespace {

bool grassBelow(const PassiveAnimalEntity& mob, const AiContext& context) {
    if (!context.getBlockId) return false;
    const int bx = static_cast<int>(std::floor(mob.getX()));
    const int by = static_cast<int>(std::floor(mob.getY()));
    const int bz = static_cast<int>(std::floor(mob.getZ()));
    return context.getBlockId(bx, by - 1, bz) ==
           static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK);
}

} // namespace

EatGrassGoal::EatGrassGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::LOOK, GoalControl::JUMP});
}

bool EatGrassGoal::canStart() {
    // Java rolls nextInt(1000) for adults and nextInt(50) for babies.
    if (mob_.nextInt(1000) != 0) return false;
    if (context_ && !context_->mobGriefing) return false;
    return context_ && grassBelow(mob_, *context_);
}

bool EatGrassGoal::shouldContinue() {
    return timer_ > 0;
}

void EatGrassGoal::start() {
    timer_ = 40;
    mob_.setSteerVelocity(0.0, 0.0);
    mob_.onEatingGrass();
}

void EatGrassGoal::stop() {
    timer_ = 0;
}

void EatGrassGoal::tick() {
    timer_ = std::max(0, timer_ - 1);
    if (timer_ != 4 || !context_ || !context_->mobGriefing || !context_->setBlockId) return;
    const int bx = static_cast<int>(std::floor(mob_.getX()));
    const int by = static_cast<int>(std::floor(mob_.getY()));
    const int bz = static_cast<int>(std::floor(mob_.getZ()));
    if (context_->getBlockId &&
        context_->getBlockId(bx, by - 1, bz) ==
            static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK)) {
        context_->setBlockId(bx, by - 1, bz,
                             static_cast<std::uint16_t>(block::BlockId::DIRT));
    }
    mob_.onEatingGrass();
}

} // namespace entity::ai
