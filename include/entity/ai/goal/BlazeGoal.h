#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

/**
 * BlazeGoal — Java BlazeEntity's hover/chase behavior, simplified:
 * the blaze picks a hover point near its current position (or near the
 * player when one is close) and steers toward it in 3D. The actual
 * fireball shot is driven by the server, not the goal.
 */
class BlazeGoal : public Goal {
public:
    explicit BlazeGoal(PassiveAnimalEntity& mob);

    bool canStart() override { return true; }
    bool shouldContinue() override { return true; }
    void start() override;
    void stop() override;
    void tick() override;

private:
    void pickTarget(bool nearPlayer);
    void faceToward(double x, double z);

    PassiveAnimalEntity& mob_;
    double targetX_ = 0.0;
    double targetY_ = 0.0;
    double targetZ_ = 0.0;
    int retargetTicks_ = 0;
    int stuckTicks_ = 0;
    double lastX_ = 0.0;
    double lastZ_ = 0.0;
};

} // namespace entity::ai
