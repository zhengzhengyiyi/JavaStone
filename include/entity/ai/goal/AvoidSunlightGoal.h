#pragma once

#include "entity/ai/goal/Goal.h"

#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.AvoidSunlightGoal (and the
// skeleton-family EscapeSunlightGoal behaviour): while the mob is
// exposed to daylight it steers toward the nearest shaded position.
// Java implements this as a navigator flag; ours picks random candidate
// spots and keeps the first that isn't sun-exposed.
class AvoidSunlightGoal : public Goal {
public:
    explicit AvoidSunlightGoal(PassiveAnimalEntity& mob, double speed = 1.0);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    bool exposed() const;
    bool findShadeTarget();
    void steerTowardTarget();

    PassiveAnimalEntity& mob_;
    double speed_;
    int repickTicks_ = 0;
    bool hasTarget_ = false;
    double targetX_ = 0.0;
    double targetY_ = 0.0;
    double targetZ_ = 0.0;
};

} // namespace entity::ai
