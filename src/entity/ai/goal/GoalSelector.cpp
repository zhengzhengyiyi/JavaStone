#include "entity/ai/goal/GoalSelector.h"

#include <algorithm>

namespace entity::ai {

void GoalSelector::add(int weight, std::unique_ptr<Goal> goal) {
    entries_.push_back(Entry{weight, std::move(goal), false});
}

std::size_t GoalSelector::controlIndex(GoalControl control) {
    return static_cast<std::size_t>(control);
}

void GoalSelector::tick(const AiContext& context) {
    for (auto& entry : entries_) {
        entry.goal->setContext(&context);
    }

    // Stop running goals that can no longer continue.
    for (auto& entry : entries_) {
        if (!entry.running) continue;
        const bool controlsStolen = std::any_of(entry.goal->getControls().begin(),
            entry.goal->getControls().end(), [&](GoalControl control) {
                return controlOwners_[controlIndex(control)] != &entry;
            });
        if (controlsStolen || !entry.goal->shouldContinue()) {
            entry.goal->stop();
            entry.running = false;
            for (GoalControl control : entry.goal->getControls()) {
                if (controlOwners_[controlIndex(control)] == &entry) {
                    controlOwners_[controlIndex(control)] = nullptr;
                }
            }
        }
    }

    // Start new goals in insertion order (lower weight wins contested controls).
    for (auto& entry : entries_) {
        if (entry.running || !entry.goal->canStart()) continue;
        bool allowed = true;
        for (GoalControl control : entry.goal->getControls()) {
            Entry* owner = controlOwners_[controlIndex(control)];
            if (owner && owner->running &&
                !(owner->goal->canStop() && entry.weight < owner->weight)) {
                allowed = false;
                break;
            }
        }
        if (!allowed) continue;
        for (GoalControl control : entry.goal->getControls()) {
            Entry* owner = controlOwners_[controlIndex(control)];
            if (owner && owner->running) {
                owner->goal->stop();
                owner->running = false;
            }
            controlOwners_[controlIndex(control)] = &entry;
        }
        entry.running = true;
        entry.goal->start();
    }

    for (auto& entry : entries_) {
        if (entry.running) entry.goal->tick();
    }
}

} // namespace entity::ai
