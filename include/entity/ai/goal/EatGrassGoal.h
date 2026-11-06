#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.EatGrassGoal: a sheep occasionally
// stops and eats the grass block under it, turning it back into dirt.
class EatGrassGoal : public Goal {
public:
    explicit EatGrassGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

    int getTimer() const { return timer_; }

private:
    PassiveAnimalEntity& mob_;
    int timer_ = 0;
};

} // namespace entity::ai
