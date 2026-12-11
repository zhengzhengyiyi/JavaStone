#include "entity/ai/goal/SwimGoal.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

// Steer-Y values for the swim channel (see tickWithCollision: the swim
// integrator converges velocityY to ~7.5*steer - 0.075 blocks/tick).
constexpr double SWIM_UP = 0.08;    // ~4 b/s while submerged
constexpr double SWIM_FLOAT = 0.015; // slight positive buoyancy at surface

} // namespace

SwimGoal::SwimGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::JUMP});
}

bool SwimGoal::headUnderwater() const {
    if (!context_ || !context_->getBlockId) return false;
    const double headY = mob_.getY() + mob_.getHeight() * 0.85;
    const int bx = static_cast<int>(std::floor(mob_.getX()));
    const int by = static_cast<int>(std::floor(headY));
    const int bz = static_cast<int>(std::floor(mob_.getZ()));
    return context_->getBlockId(bx, by, bz) ==
           static_cast<std::uint16_t>(block::BlockId::WATER);
}

bool SwimGoal::canStart() {
    // Java: touching water deeper than the mob's wading threshold.
    // Ours: in water, off the ground, and the head is underwater.
    return mob_.isInWater() && !mob_.isOnGround() && headUnderwater();
}

bool SwimGoal::shouldContinue() {
    // Keep swimming until the mob can stand or leaves the water; the
    // tick() buoyancy term decides up vs. float.
    return mob_.isInWater() && !mob_.isOnGround();
}

void SwimGoal::start() { mob_.setSwimSteerY(SWIM_UP); }

void SwimGoal::stop() { mob_.setSwimSteerY(0.0); }

void SwimGoal::tick() { mob_.setSwimSteerY(headUnderwater() ? SWIM_UP : SWIM_FLOAT); }

} // namespace entity::ai
