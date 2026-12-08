#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Java PhantomEntity.attack: circles ~10-15 blocks above the player,
// then periodically dives straight at them. Contact deals damage plus
// hunger (handled via hurtPlayer + applyPlayerEffect in tick).
// Also used for vex (same swoop pattern at smaller range).
class PhantomSwoopGoal : public Goal {
public:
    explicit PhantomSwoopGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    int phaseTimer_ = 0;    // ticks left in current circle/dive phase
    bool diving_ = false;
    double orbitAngle_ = 0.0;
};

} // namespace entity::ai
