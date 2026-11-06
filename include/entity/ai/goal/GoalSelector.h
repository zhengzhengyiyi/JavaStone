#pragma once

#include "entity/ai/AiContext.h"
#include "entity/ai/goal/Goal.h"

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace entity::ai {

/**
 * Runs a set of weighted goals, one per GoalControl at a time.
 * Mirrors net.minecraft.entity.ai.goal.GoalSelector + WeightedGoal.
 */
class GoalSelector {
public:
    void add(int weight, std::unique_ptr<Goal> goal);
    void tick(const AiContext& context);

private:
    struct Entry {
        int weight = 0;
        std::unique_ptr<Goal> goal;
        bool running = false;
    };

    static constexpr std::size_t CONTROL_COUNT = 4;
    static std::size_t controlIndex(GoalControl control);

    std::vector<Entry> entries_;
    std::array<Entry*, CONTROL_COUNT> controlOwners_{};
};

} // namespace entity::ai
