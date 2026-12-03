#pragma once

#include "entity/ai/goal/Goal.h"
#include "util/math/Box.h"

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

/**
 * GolemGoal — simplified Java IronGolemEntity AI: seeks and melee-attacks
 * the nearest hostile mob (Category::Monster) within ~16 blocks, wandering
 * normally otherwise. Hostiles are found through AiContext::nearestHostile
 * and hurt through AiContext::damageEntity; both are supplied by the
 * server tick, so the goal degrades to a no-op off-server.
 */
class GolemGoal : public Goal {
public:
    explicit GolemGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    int targetId_ = -1;
    Math::Vec3d targetPos_{};
    int attackCooldown_ = 0;
    int retargetCooldown_ = 0;
};

} // namespace entity::ai
