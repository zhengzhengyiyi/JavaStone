#pragma once

#include "entity/ai/goal/Goal.h"

#include <cstdint>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Generic hostile melee goal — Java's MeleeAttackGoal. Chases the
// nearest player within aggroRange and hits with hurtPlayer when in
// reach. Parameterized per mob (speed/damage/reach/cooldown/effect).
class HostileMeleeGoal : public Goal {
public:
    HostileMeleeGoal(PassiveAnimalEntity& mob, double speed, float damage,
                     double reach, int attackCooldownTicks,
                     int effectId = -1, int effectAmplifier = 0,
                     int effectDurationTicks = 0, double aggroRange = 16.0);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    float damage_;
    double reach_;
    int cooldownTicks_;
    int effectId_;
    int effectAmplifier_;
    int effectDurationTicks_;
    double aggroRange_;
    int attackCooldown_ = 0;
    bool provoked_ = false;
};

} // namespace entity::ai
