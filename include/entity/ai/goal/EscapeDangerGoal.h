#pragma once

#include "entity/ai/goal/WanderAroundGoal.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.EscapeDangerGoal: while the mob
// remembers being attacked (fleeTime_ > 0) it runs away from the attacker.
class EscapeDangerGoal : public WanderAroundGoal {
public:
    EscapeDangerGoal(PassiveAnimalEntity& mob, double speed);

    bool canStart() override;
    void start() override;

protected:
    std::optional<Math::Vec3d> getWanderTarget() override;
};

} // namespace entity::ai
