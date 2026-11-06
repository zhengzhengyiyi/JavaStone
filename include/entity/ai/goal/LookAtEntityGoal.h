#pragma once

#include "entity/ai/goal/Goal.h"
#include "util/math/Box.h"

#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.LookAtEntityGoal: stares at the
// nearest player for 40-80 ticks when one is within range.
class LookAtEntityGoal : public Goal {
public:
    LookAtEntityGoal(PassiveAnimalEntity& mob, float range, float chance = 0.02f);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    float range_;
    float chance_;
    int lookTime_ = 0;
    std::optional<Math::Vec3d> target_;
};

} // namespace entity::ai
