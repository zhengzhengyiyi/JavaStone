#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace Math {
struct Vec3d;
}

namespace entity::ai {

// Port of Java CreeperIgniteGoal + CreeperEntity fuse logic: the creeper
// only ignites when the target is within 3 blocks and visible; while the
// target stays within 7 blocks and in line of sight the fuse counts up
// 0->30 (Java currentFuseTime += fuseSpeed). If the target escapes the
// 7-block radius or breaks line of sight the fuse counts back down —
// a missed target defuses the creeper instead of detonating it. At 30 it
// explodes with power 3 and dies.
class CreeperFuseGoal : public Goal {
public:
    explicit CreeperFuseGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

    // Java currentFuseTime: 0 = calm, counts up to 30 = detonation.
    int getFuseTime() const { return fuseTime_; }
    bool isIgnited() const { return fuseTime_ > 0; }

private:
    double distSqTo(const Math::Vec3d& player) const;

    PassiveAnimalEntity& mob_;
    int fuseSpeed_ = 0;  // Java FUSE_SPEED tracked data: -1 defuse, 0 idle, 1 burn
    int fuseTime_ = 0;   // Java currentFuseTime: 0..30
};

} // namespace entity::ai
