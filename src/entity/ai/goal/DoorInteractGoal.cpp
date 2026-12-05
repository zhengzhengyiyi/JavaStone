#include "entity/ai/goal/DoorInteractGoal.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

// Probe distances ahead of the entity centre (Java checks the next ~2
// path nodes; our steering AI has no path, so a short forward cone is
// the equivalent).
constexpr double PROBE_NEAR = 0.55;
constexpr double PROBE_FAR = 1.05;
// Close the door once the villager has fully passed the panel.
constexpr double PASS_DIST_SQ = 1.9 * 1.9;
constexpr double GIVE_UP_DIST_SQ = 3.5 * 3.5;
// Safety net so a stuck/teleported villager never leaves a door open.
constexpr int MAX_TICKS = 100;

bool isClosedWoodenDoor(std::uint16_t id) {
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& name = def.name;
    if (name.size() < 5 ||
        name.compare(name.size() - 5, 5, "_door") != 0 ||
        name == "minecraft:iron_door") return false;
    return !block::Blocks::isDoorOpen(id);
}

} // namespace

DoorInteractGoal::DoorInteractGoal(PassiveAnimalEntity& mob) : mob_(mob) {}

bool DoorInteractGoal::findDoorAhead() {
    const double yawRad = mob_.getYaw() * (M_PI / 180.0);
    const double fx = -std::sin(yawRad);
    const double fz = std::cos(yawRad);
    const double baseY = std::floor(mob_.getY());
    const int feetY = static_cast<int>(baseY);

    for (const double dist : {PROBE_NEAR, PROBE_FAR}) {
        const double px = mob_.getX() + fx * dist;
        const double pz = mob_.getZ() + fz * dist;
        const int bx = static_cast<int>(std::floor(px));
        const int bz = static_cast<int>(std::floor(pz));
        // Doors occupy the lower half at feet level and the upper half
        // one block up; probing both covers either click height.
        for (const int dy : {0, 1}) {
            const std::uint16_t id =
                context_->getBlockId(bx, feetY + dy, bz);
            if (!isClosedWoodenDoor(id)) continue;
            doorX_ = bx;
            doorY_ = feetY + dy;
            doorZ_ = bz;
            return true;
        }
    }
    return false;
}

bool DoorInteractGoal::canStart() {
    if (!context_ || !context_->setDoorOpen || !context_->getBlockId)
        return false;
    // Only while actually walking — an idle villager facing a door
    // shouldn't swing it (Java gates on the mob being mid-path). The
    // steer channels are zeroed before goals run, so use the walk-cycle
    // amplitude, which reflects last tick's real displacement.
    if (mob_.getWalkSwing() < 0.05f) return false;
    return findDoorAhead();
}

bool DoorInteractGoal::shouldContinue() {
    if (!context_ || !context_->setDoorOpen) return false;
    if (++ticksRunning_ > MAX_TICKS) return false;
    const double dx = doorX_ + 0.5 - mob_.getX();
    const double dz = doorZ_ + 0.5 - mob_.getZ();
    return dx * dx + dz * dz <= GIVE_UP_DIST_SQ;
}

void DoorInteractGoal::start() {
    openedByUs_ = false;
    ticksRunning_ = 0;
    // Open both halves (setDoorOpen handles the pair, like Java's
    // DoorBlock.setOpen which flips OPEN on the clicked half and the
    // neighbour shares the same state through the block itself).
    openedByUs_ = context_->setDoorOpen(doorX_, doorY_, doorZ_, true);
}

void DoorInteractGoal::stop() {
    // Java LongDoorInteractGoal.stop: close the door we opened once the
    // villager is clear of it (or the goal is interrupted).
    if (openedByUs_ && context_ && context_->setDoorOpen) {
        context_->setDoorOpen(doorX_, doorY_, doorZ_, false);
    }
    openedByUs_ = false;
}

void DoorInteractGoal::tick() {
    const double dx = doorX_ + 0.5 - mob_.getX();
    const double dz = doorZ_ + 0.5 - mob_.getZ();
    if (dx * dx + dz * dz <= PASS_DIST_SQ) {
        // Fully through — close it behind us like LongDoorInteractGoal.
        if (openedByUs_ && context_->setDoorOpen)
            context_->setDoorOpen(doorX_, doorY_, doorZ_, false);
        openedByUs_ = false;
    }
}

} // namespace entity::ai
