#pragma once

#include "entity/ai/goal/Goal.h"

#include <cstdint>
#include <functional>
#include <random>
#include <string>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Java SkeletonEntity/PillagerEntity ranged attack (BowAttackGoal /
// CrossbowAttackGoal simplified): keeps 8-15 blocks from the player,
// strafes while cooling down, then fires an arrow via shootProjectile.
// Stray arrows carry slowness; the effect fields are per-mob config.
class HostileRangedGoal : public Goal {
public:
    HostileRangedGoal(PassiveAnimalEntity& mob, double speed,
                     int shootCooldownTicks, int effectId = -1,
                     int effectAmplifier = 0, int effectDurationTicks = 0,
                     float arrowDamage = 3.0f, double preferredRange = 10.0,
                     std::function<bool(const AiContext&)> targetGate = nullptr);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    int cooldownTicks_;
    int effectId_;
    int effectAmplifier_;
    int effectDurationTicks_;
    float arrowDamage_;
    double preferredRange_;
    std::function<bool(const AiContext&)> targetGate_;
    int shootTimer_ = 0;
    int strafeDir_ = 1;
    std::mt19937 rng_;
};

} // namespace entity::ai
