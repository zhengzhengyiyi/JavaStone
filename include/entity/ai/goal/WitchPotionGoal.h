#pragma once

#include "entity/ai/goal/Goal.h"

#include <random>
#include <string>
#include <vector>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Java WitchEntity.throwPotion: keeps ~10 blocks from the player and
// lobs splash potions on a cooldown. Potion type follows Java's
// weighting — harming up close, otherwise slowness/poison/weakness.
class WitchPotionGoal : public Goal {
public:
    explicit WitchPotionGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    int throwTimer_ = 0;
    std::mt19937 rng_;
};

} // namespace entity::ai
