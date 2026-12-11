#pragma once

#include <cstdint>
#include <initializer_list>
#include <vector>

namespace entity::ai {

struct AiContext;

// Mirrors net.minecraft.entity.ai.goal.Goal.Control
enum class GoalControl : std::uint8_t {
    MOVE,
    LOOK,
    JUMP,
    TARGET
};

/**
 * Base class for entity AI goals.
 * Mirrors net.minecraft.entity.ai.goal.Goal
 */
class Goal {
public:
    virtual ~Goal() = default;

    virtual bool canStart() = 0;
    virtual bool shouldContinue() { return canStart(); }
    virtual bool canStop() const { return true; }

    virtual void start() {}
    virtual void stop() {}
    virtual void tick() {}

    virtual void setControls(std::initializer_list<GoalControl> controls);
    const std::vector<GoalControl>& getControls() const { return controls_; }

    // Called by GoalSelector before canStart/shouldContinue/tick.
    virtual void setContext(const AiContext* context) { context_ = context; }
    const AiContext* getContext() const { return context_; }

protected:
    std::vector<GoalControl> controls_;
    const AiContext* context_ = nullptr;
};

// Wraps an angle difference into [-180, 180] and steps toward the target.
float turnTowards(float current, float target, float maxStep);

} // namespace entity::ai
