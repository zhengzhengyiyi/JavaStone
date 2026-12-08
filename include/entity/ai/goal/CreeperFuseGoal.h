#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Java CreeperEntity.swellGoal + explode: chase the player; inside ~3
// blocks start a 30-tick fuse (Java fuseTime 30), then explode with
// power 3 and die. Leaving the blast radius mid-fuse defuses it.
class CreeperFuseGoal : public Goal {
public:
    explicit CreeperFuseGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

    // 0 = calm, otherwise ticks remaining until detonation (render swell).
    int getFuseTime() const { return fuseTime_; }
    bool isIgnited() const { return fuseTime_ > 0; }

private:
    PassiveAnimalEntity& mob_;
    int fuseTime_ = -1;   // -1 = not fused; >=0 counts down to boom
};

} // namespace entity::ai
