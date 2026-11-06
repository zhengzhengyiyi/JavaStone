#pragma once

#include "util/math/Box.h"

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
};

} // namespace entity::ai
