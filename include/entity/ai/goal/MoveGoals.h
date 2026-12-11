#pragma once

#include "entity/ai/goal/Goal.h"
#include "entity/ai/goal/WanderAroundGoal.h"
#include "util/math/Box.h"

#include <functional>
#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.MoveToTargetPosGoal: steer toward a
// fixed point until within arrive distance. Base for the GoTo* goals.
class MoveToTargetPosGoal : public Goal {
public:
    MoveToTargetPosGoal(PassiveAnimalEntity& mob, double speed,
                        double arriveDist = 1.0);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

    void setTarget(double x, double y, double z) {
        hasTarget_ = true;
        targetX_ = x;
        targetY_ = y;
        targetZ_ = z;
        reached_ = false;
    }
    void clearTarget() { hasTarget_ = false; }

protected:
    void faceTarget(double x, double z);
    void steerToward(double speed);

    PassiveAnimalEntity& mob_;
    double speed_;
    double arriveDist_;
    double targetX_ = 0.0, targetY_ = 0.0, targetZ_ = 0.0;
    bool hasTarget_ = false;
    bool reached_ = false;
    int ticksRunning_ = 0;
};

// Mirrors GoToWalkTargetGoal: steers to the mob's walk target, which other
// goals (job sites, village centers) publish via setWalkTarget.
class GoToWalkTargetGoal : public MoveToTargetPosGoal {
public:
    GoToWalkTargetGoal(PassiveAnimalEntity& mob, double speed,
                       int chance = 200, double distance = 16.0);
    bool canStart() override;
    void stop() override;

private:
    int chance_;
    double distance_;
};

// Mirrors GoToEntityGoal: steers to a live entity position supplied by
// posProvider (re-queried each tick so moving targets are tracked).
class GoToEntityGoal : public MoveToTargetPosGoal {
public:
    GoToEntityGoal(PassiveAnimalEntity& mob, double speed, double distance,
                   std::function<std::optional<Math::Vec3d>()> posProvider,
                   double arriveDist = 1.0);
    bool canStart() override;
    bool shouldContinue() override;
    void tick() override;

private:
    double distance_;
    std::function<std::optional<Math::Vec3d>()> posProvider_;
};

// Mirrors GoToEntityTargetGoal: steers to the position of the entity that
// the tracked target is itself targeting (chase-the-chasee), via provider.
class GoToEntityTargetGoal : public MoveToTargetPosGoal {
public:
    GoToEntityTargetGoal(PassiveAnimalEntity& mob, double speed,
                         double distance,
                         std::function<std::optional<Math::Vec3d>()>
                             posProvider,
                         double arriveDist = 1.0);
    bool canStart() override;
    bool shouldContinue() override;
    void tick() override;

private:
    double distance_;
    std::function<std::optional<Math::Vec3d>()> posProvider_;
};

// Mirrors MoveIntoWaterGoal: land-bound aquatic mobs steer to the nearest
// water block within a small box when standing on ground.
class MoveIntoWaterGoal : public Goal {
public:
    MoveIntoWaterGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double targetX_ = 0.0, targetZ_ = 0.0;
    bool hasTarget_ = false;
};

// Mirrors SwimAroundGoal: WanderAroundGoal whose targets must be water
// blocks (fish/squid-style wandering that never leaves the water).
class SwimAroundGoal : public WanderAroundGoal {
public:
    SwimAroundGoal(PassiveAnimalEntity& mob, double speed, int chance = 120);

protected:
    std::optional<Math::Vec3d> getWanderTarget() override;
};

// Mirrors BreatheAirGoal: counts consecutive ticks with eyes in water and
// steers toward the surface once the air supply would be running out
// (Java getAir() < 140 ≈ 160 submerged ticks from a full 300).
class BreatheAirGoal : public Goal {
public:
    BreatheAirGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    bool canStop() const override { return false; }
    void start() override;
    void tick() override;

private:
    bool eyesInWater() const;
    void moveToAir();

    PassiveAnimalEntity& mob_;
    int submergedTicks_ = 0;
};

// Mirrors DolphinJumpGoal: dolphins in water near the surface burst upward
// (swim steer + jump) when a target or fish is above them.
class DolphinJumpGoal : public Goal {
public:
    DolphinJumpGoal(PassiveAnimalEntity& mob, double chance = 50);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    int chance_;
    int runTicks_ = 0;
};

// Mirrors DiveJumpingGoal: dolphins dive steeply when their target is
// below them (steep downward swim).
class DiveJumpingGoal : public Goal {
public:
    DiveJumpingGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
};

} // namespace entity::ai
