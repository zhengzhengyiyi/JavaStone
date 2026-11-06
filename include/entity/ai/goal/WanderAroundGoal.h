#pragma once

#include "entity/ai/goal/Goal.h"
#include "util/math/Box.h"

#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.WanderAroundGoal: picks a random
// reachable point and steers the mob toward it.
class WanderAroundGoal : public Goal {
public:
    WanderAroundGoal(PassiveAnimalEntity& mob, double speed, int chance = 120);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

    void ignoreChanceOnce() { ignoringChance_ = true; }
    void setChance(int chance) { chance_ = chance; }

protected:
    virtual std::optional<Math::Vec3d> getWanderTarget();
    void faceTarget(double x, double z);
    void steerTowardTarget();
    void noteProgress();

    PassiveAnimalEntity& mob_;
    double speed_;
    double targetX_ = 0.0;
    double targetY_ = 0.0;
    double targetZ_ = 0.0;
    int chance_;
    bool ignoringChance_ = false;
    bool reached_ = false;
    int runTicks_ = 0;
    int stuckTicks_ = 0;
    double lastX_ = 0.0;
    double lastZ_ = 0.0;
};

} // namespace entity::ai
