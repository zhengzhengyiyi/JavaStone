#pragma once

#include "util/math/Box.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

namespace entity::ai {

/**
 * World view exposed to entity AI goals. Mirrors the bits of World/ServerWorld
 * that goals need: collision queries, block lookups and the nearest player.
 * Any callback left empty degrades gracefully (no collision / air blocks /
 * no player / grass cannot be eaten).
 */
struct AiContext {
    std::function<bool(const Math::Box&)> collides;
    // Returns the raw block id at a world position, or AIR when unknown.
    std::function<std::uint16_t(int, int, int)> getBlockId;
    // Optional world edit used by EatGrassGoal. Returns false when unsupported.
    std::function<bool(int, int, int, std::uint16_t)> setBlockId;
    // Feet position of the nearest player, when one exists.
    std::function<std::optional<Math::Vec3d>()> nearestPlayer;
    // Slipperiness of the ground under the given bounds (default 0.6).
    // Mirrors BlockState.getSlipperiness used by LivingEntity travel friction.
    std::function<float(const Math::Box&)> getSlipperiness;
    // Mirrors the mobGriefing gamerule: when false, goals must not modify the world.
    bool mobGriefing = true;
    // Hostile-mob hooks (Java MobEntity.attack / EndermanEntity stare
    // aggro). playerLookAngles returns the player's (yaw, pitch); when
    // unset, stare-based aggro simply never triggers. hurtPlayer deals
    // `amount` damage to the player (armor reduction is the impl's job).
    std::function<std::optional<std::array<float, 2>>()> playerLookAngles;
    std::function<void(float)> hurtPlayer;
    // Iron-golem hooks (Java IronGolemEntity.attackMob): nearestHostile
    // returns the closest Category::Monster entity within maxDistance of
    // (x,y,z) — feet position + entity id; damageEntity deals `amount`
    // damage to a hostile entity id. Both empty = no golem combat.
    std::function<std::optional<std::pair<int, Math::Vec3d>>(
        double, double, double, double)> nearestHostile;
    std::function<void(int, float)> damageEntity;
    // Villager POI job claiming (Java VillagerEntity brain WORK activity):
    // villagerNeedsJob reports whether the entity is unemployed; findJobSite
    // scans for the nearest unclaimed job-site block; claimJobSite marks it
    // and assigns the profession server-side.
    std::function<bool(int)> villagerNeedsJob;
    std::function<std::optional<Math::Vec3d>(double, double, double, double)>
        findJobSite;
    std::function<bool(int, const Math::Vec3d&)> claimJobSite;
    // Java DoorInteractGoal/OpenDoorsTask: sets a wooden door's "open"
    // state on both halves (iron doors excluded). Returns false when the
    // block at (x,y,z) is not a wooden door.
    std::function<bool(int, int, int, bool)> setDoorOpen;
};

} // namespace entity::ai
