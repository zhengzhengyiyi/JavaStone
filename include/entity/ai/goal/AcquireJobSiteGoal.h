#pragma once

#include "entity/ai/goal/Goal.h"
#include "util/math/Box.h"

#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

/**
 * AcquireJobSiteGoal — simplified Java VillagerEntity brain: an
 * unemployed villager walks to the nearest unclaimed job-site block
 * (POI) and claims it, which assigns its profession server-side.
 * Nitwits and employed villagers never start this goal.
 */
class AcquireJobSiteGoal : public Goal {
public:
    explicit AcquireJobSiteGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    static constexpr double SEARCH_RANGE = 48.0;
    static constexpr double ARRIVE_RANGE = 2.2;
    static constexpr double SPEED = 0.35;
    static constexpr int RESCAN_TICKS = 100; // ~5s between failed scans

    PassiveAnimalEntity& mob_;
    std::optional<Math::Vec3d> target_;
    int rescanCooldown_ = 0;
    int stuckTicks_ = 0;
    double lastX_ = 0.0;
    double lastZ_ = 0.0;
};

} // namespace entity::ai
