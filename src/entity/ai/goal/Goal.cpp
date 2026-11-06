#include "entity/ai/goal/Goal.h"

#include <cmath>

namespace entity::ai {

void Goal::setControls(std::initializer_list<GoalControl> controls) {
    controls_.assign(controls.begin(), controls.end());
}

float turnTowards(float current, float target, float maxStep) {
    float delta = std::fmod(target - current + 540.0f, 360.0f) - 180.0f;
    if (delta > maxStep) delta = maxStep;
    if (delta < -maxStep) delta = -maxStep;
    return current + delta;
}

} // namespace entity::ai
