#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.LookAroundGoal: periodically turns to
// look in a random direction for 20-40 ticks.
class LookAroundGoal : public Goal {
public:
    explicit LookAroundGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double deltaX_ = 0.0;
    double deltaZ_ = 0.0;
    int lookTime_ = 0;
};

} // namespace entity::ai
