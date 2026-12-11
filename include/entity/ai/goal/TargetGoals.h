#pragma once

#include "entity/ai/goal/Goal.h"
#include "util/math/Box.h"

#include <functional>
#include <memory>
#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.goal.WeightedGoal: decorates a goal with
// a priority weight used by canBeReplacedBy comparisons.
class WeightedGoal : public Goal {
public:
    WeightedGoal(int weight, std::unique_ptr<Goal> goal)
        : weight_(weight), goal_(std::move(goal)) {}

    bool canBeReplacedBy(const WeightedGoal& other) const {
        return goal_->canStop() && other.weight_ < weight_;
    }

    bool canStart() override { return goal_->canStart(); }
    bool shouldContinue() override { return goal_->shouldContinue(); }
    bool canStop() const override { return goal_->canStop(); }
    void start() override { goal_->start(); }
    void stop() override { goal_->stop(); }
    void tick() override { goal_->tick(); }
    void setControls(std::initializer_list<GoalControl> controls) override {
        controls_ = controls;
        goal_->setControls(controls);
    }
    void setContext(const AiContext* context) override {
        Goal::setContext(context);
        goal_->setContext(context);
    }

    int weight() const { return weight_; }
    Goal& goal() { return *goal_; }
    bool isRunning() const { return running_; }

private:
    int weight_;
    std::unique_ptr<Goal> goal_;
    bool running_ = false;
};

// Mirrors net.minecraft.entity.ai.goal.TrackTargetGoal: keeps a tracked
// target position alive while the provider still reports a valid target
// inside follow range (and visible when checkVisibility is set).
class TrackTargetGoal : public Goal {
public:
    TrackTargetGoal(PassiveAnimalEntity& mob,
                    std::function<std::optional<Math::Vec3d>()> targetProvider,
                    bool checkVisibility = true, double followRange = 16.0);

    bool shouldContinue() override;
    void start() override;
    void stop() override;

    void setMaxTimeWithoutVisibility(int ticks) {
        maxTimeWithoutVisibility_ = ticks;
    }
    bool hasTarget() const { return hasTarget_; }
    const Math::Vec3d& targetPos() const { return targetPos_; }

protected:
    // Re-queries the provider; returns false when the target is gone.
    bool refreshTarget();

    PassiveAnimalEntity& mob_;
    std::function<std::optional<Math::Vec3d>()> targetProvider_;
    bool checkVisibility_;
    double followRange_;
    int timeWithoutVisibility_ = 0;
    int maxTimeWithoutVisibility_ = 60;
    Math::Vec3d targetPos_{};
    bool hasTarget_ = false;
};

// Mirrors net.minecraft.entity.ai.goal.FollowTargetGoal: acquires a target
// through findTarget (reciprocalChance roll) then tracks it via
// TrackTargetGoal. Steers toward the target — in our architecture the
// chase itself is this goal's job (Java delegates to attack goals).
class FollowTargetGoal : public TrackTargetGoal {
public:
    FollowTargetGoal(PassiveAnimalEntity& mob,
                     std::function<std::optional<Math::Vec3d>()> findTarget,
                     int reciprocalChance, bool checkVisibility = true,
                     double followRange = 16.0, double speed = 0.2);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    int reciprocalChance_;
    double speed_;
};

// Mirrors DisableableFollowTargetGoal: FollowTargetGoal with an enabled
// flag (raid leaders disable adds when a raid ends).
class DisableableFollowTargetGoal : public FollowTargetGoal {
public:
    DisableableFollowTargetGoal(PassiveAnimalEntity& mob,
                                std::function<std::optional<Math::Vec3d>()>
                                    findTarget,
                                int reciprocalChance, bool checkVisibility = true,
                                double followRange = 16.0, double speed = 0.2)
        : FollowTargetGoal(mob, std::move(findTarget), reciprocalChance,
                           checkVisibility, followRange, speed) {}

    void setEnabled(bool enabled) { enabled_ = enabled; }

    bool canStart() override { return enabled_ && FollowTargetGoal::canStart(); }

private:
    bool enabled_ = true;
};

// Mirrors net.minecraft.entity.ai.goal.RevengeGoal: while the mob is
// provoked (fleeTime_ > 0, set when it takes damage) it charges the
// nearest player — Java tracks the attacker entity; our attacker is always
// the player, matching HostileMeleeGoal's provokedOnly aggro model.
class RevengeGoal : public Goal {
public:
    RevengeGoal(PassiveAnimalEntity& mob, double speed = 0.3,
                double reach = 1.8, float damage = 3.0f);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double speed_;
    double reach_;
    float damage_;
    double attackCooldown_ = 0.0;
};

// Mirrors TrackIronGolemTargetGoal: the golem acquires its nearest hostile
// and faces it (TARGET control); GolemGoal handles the actual attack.
class TrackIronGolemTargetGoal : public Goal {
public:
    TrackIronGolemTargetGoal(PassiveAnimalEntity& mob, double range = 16.0);

    bool canStart() override;
    bool shouldContinue() override;
    void stop() override;
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double range_;
    Math::Vec3d targetPos_{};
    bool hasTarget_ = false;
};

// Mirrors IronGolemLookGoal: LOOK-control goal that faces the golem's
// current hostile target (or the player when no hostile is near).
class IronGolemLookGoal : public Goal {
public:
    IronGolemLookGoal(PassiveAnimalEntity& mob, double range = 6.0);

    bool canStart() override { return true; }
    void tick() override;

private:
    PassiveAnimalEntity& mob_;
    double range_;
};

} // namespace entity::ai
