#include "entity/ai/goal/LookAroundGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {

LookAroundGoal::LookAroundGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool LookAroundGoal::canStart() {
    return mob_.nextFloat() < 0.02f;
}

bool LookAroundGoal::shouldContinue() {
    return lookTime_ >= 0;
}

void LookAroundGoal::start() {
    const double angle = M_PI * 2.0 * mob_.nextFloat();
    deltaX_ = std::cos(angle);
    deltaZ_ = std::sin(angle);
    lookTime_ = 20 + mob_.nextInt(20);
}

void LookAroundGoal::tick() {
    --lookTime_;
    const float desiredYaw = static_cast<float>(
        std::atan2(-deltaX_, deltaZ_) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), desiredYaw, 45.0f),
                      turnTowards(mob_.getPitch(), 0.0f, 10.0f));
}

} // namespace entity::ai
