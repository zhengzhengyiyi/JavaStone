#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Java SpiderEntity leap: when the target is within a few blocks on
// roughly the same level, the spider hops toward them — used on top of
// the normal melee chase so spiders can close gaps and climb jumps.
class MobLeapGoal : public Goal {
public:
    explicit MobLeapGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    int leapCooldown_ = 0;
};

} // namespace entity::ai
