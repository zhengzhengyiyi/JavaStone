#pragma once

#include "entity/ai/goal/WanderAroundGoal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.WanderAroundFarGoal: prefers distant
// ground targets so animals roam instead of pacing a tiny area.
class WanderAroundFarGoal : public WanderAroundGoal {
public:
    WanderAroundFarGoal(PassiveAnimalEntity& mob, double speed, float probability = 0.001f);

protected:
    std::optional<Math::Vec3d> getWanderTarget() override;

private:
    float probability_;
};

} // namespace entity::ai
