#pragma once

#include "entity/ai/goal/Goal.h"
#include "util/math/Box.h"

#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.GoToVillageGoal: villagers without a
// job site steer toward the nearest village POI (job site) so they drift
// back into the village instead of wandering off.
class GoToVillageGoal : public Goal {
public:
    GoToVillageGoal(PassiveAnimalEntity& mob, double speed = 1.2,
                    double distance = 32.0);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    double distance_;
    Math::Vec3d target_{};
    bool hasTarget_ = false;
    bool reached_ = false;
    int ticksRunning_ = 0;
};

// Mirrors MoveThroughVillageGoal: villagers wander to random points near
// their job site / village center, simulating strolling through town.
class MoveThroughVillageGoal : public Goal {
public:
    MoveThroughVillageGoal(PassiveAnimalEntity& mob, double speed = 0.6,
                           int chance = 200, double radius = 8.0);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    int chance_;
    double radius_;
    Math::Vec3d anchor_{};
    Math::Vec3d target_{};
    bool hasAnchor_ = false;
    bool hasTarget_ = false;
    bool reached_ = false;
    int ticksRunning_ = 0;
};

// Mirrors WanderAroundPointOfInterestGoal: like MoveThroughVillageGoal but
// anchored on whatever POI position the provider reports (claimed job
// site), used by villagers with professions.
class WanderAroundPointOfInterestGoal : public Goal {
public:
    WanderAroundPointOfInterestGoal(PassiveAnimalEntity& mob, double speed,
                                    int chance, double radius);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    int chance_;
    double radius_;
    Math::Vec3d target_{};
    bool hasTarget_ = false;
    bool reached_ = false;
    int ticksRunning_ = 0;
};

// Mirrors BreakDoorGoal: zombies (and husks) break wooden doors in their
// path — steer adjacent to the door, then remove it after standing ticks.
// Gated on the mobGriefing gamerule like Java's canBreakDoors path.
class BreakDoorGoal : public Goal {
public:
    BreakDoorGoal(PassiveAnimalEntity& mob, int breakTime = 60);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    bool findDoorAhead();

    PassiveAnimalEntity& mob_;
    int breakTime_;
    int doorX_ = 0, doorY_ = 0, doorZ_ = 0;
    int standingTicks_ = 0;
};

} // namespace entity::ai
