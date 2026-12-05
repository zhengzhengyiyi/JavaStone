#pragma once

#include "entity/ai/goal/Goal.h"

namespace entity {

class PassiveAnimalEntity;

namespace ai {

// Port of Java's DoorInteractGoal + VillagerEntity's OpenDoorsTask brain
// task: when a villager walks toward a closed wooden door it swings it
// open, keeps it open while passing, and closes it afterwards (like
// LongDoorInteractGoal's delayed close). Iron doors are never touched —
// Java's isWoodenDoor requires Material.WOOD. The goal takes no movement
// controls: it only edits the world, mirroring OpenDoorsTask which runs
// alongside the walking brain tasks.
class DoorInteractGoal final : public Goal {
public:
    explicit DoorInteractGoal(PassiveAnimalEntity& mob);

    bool canStart() override;
    bool shouldContinue() override;
    void start() override;
    void stop() override;
    void tick() override;

private:
    // Scans the blocks just ahead of the villager's facing for a closed
    // wooden door; on success records doorPos_ and returns true.
    bool findDoorAhead();

    PassiveAnimalEntity& mob_;
    int doorX_ = 0;
    int doorY_ = 0;
    int doorZ_ = 0;
    bool openedByUs_ = false;
    int ticksRunning_ = 0;
};

} // namespace ai
} // namespace entity
