#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.SwimGoal: while the mob is in
// water and not grounded it swims — up to the surface when its head is
// underwater, then a gentle positive buoyancy so it floats instead of
// sinking. Java drives this through the navigator's swim flag + jump
// control; our physics reads swimSteerY_ on the entity.
class SwimGoal : public Goal {
public:
    explicit SwimGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    // True when the block at head height is water (head submerged).
    bool headUnderwater() const;

    PassiveAnimalEntity& mob_;
};

} // namespace entity::ai
