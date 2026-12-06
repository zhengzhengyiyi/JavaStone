#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

/**
 * EndermanGoal — Java EndermanEntity's neutral->hostile AI, simplified:
 * the enderman turns hostile when the player looks at it (within 64
 * blocks) or when it takes damage, chases and melee-attacks the player,
 * and teleports to a nearby safe spot when stuck or randomly while
 * provoked. While calm the goal is inactive and the normal wander goals
 * run instead.
 */
class EndermanGoal : public Goal {
public:
    explicit EndermanGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    bool playerStaresAtMe() const;
    bool tryTeleport();

    PassiveAnimalEntity& mob_;
    int aggroTicks_ = 0;        // remaining provoked time (Java angerTime)
    // Java TeleportTowardsPlayerGoal.lookAtPlayerWarmup: the stare must be
    // held continuously for this many ticks before the enderman aggros.
    int stareTicks_ = 0;
    int attackCooldown_ = 0;
    int teleportCooldown_ = 0;
    int stuckTicks_ = 0;
    double lastX_ = 0.0;
    double lastZ_ = 0.0;
};

} // namespace entity::ai
