#pragma once

#include "entity/ai/goal/Goal.h"

#include <random>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Java SlimeEntity.moveControl + attack: the slime only moves by hopping.
// On the ground it periodically jumps — toward the player when one is
// near, otherwise in a random direction. Touching the player deals
// damage scaled by mob size (Java SlimeEntity damage = size).
class SlimeHopGoal : public Goal {
public:
    explicit SlimeHopGoal(PassiveAnimalEntity& mob);

    bool canStart() override { return true; }
    bool shouldContinue() override { return true; }
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    int hopCooldown_ = 0;
    double dirX_ = 0.0, dirZ_ = 0.0;
    std::mt19937 rng_;
};

} // namespace entity::ai
