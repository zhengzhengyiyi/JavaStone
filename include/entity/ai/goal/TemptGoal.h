#pragma once

#include "entity/ai/goal/Goal.h"

#include <string>
#include <unordered_set>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.TemptGoal: a passive mob follows
// the nearest player while they hold one of its breeding/tempting items
// (Java Ingredient -> our identifier set). canBeScared reproduces Java's
// "player moved or turned while close" abort.
class TemptGoal : public Goal {
public:
    TemptGoal(PassiveAnimalEntity& mob, double speed,
              std::unordered_set<std::string> food,
              bool canBeScared = true);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

    bool isActive() const { return active_; }

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    std::unordered_set<std::string> food_;
    bool canBeScared_;

    int cooldown_ = 0;
    bool active_ = false;
    bool hasPlayer_ = false;
    double lastPlayerX_ = 0.0;
    double lastPlayerY_ = 0.0;
    double lastPlayerZ_ = 0.0;
    double lastPlayerYaw_ = 0.0;
    double lastPlayerPitch_ = 0.0;
};

} // namespace entity::ai
