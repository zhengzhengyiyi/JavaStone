#include "entity/ai/TargetFinder.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

constexpr std::uint16_t AIR_ID = 0;
constexpr std::uint16_t WATER_ID = static_cast<std::uint16_t>(block::BlockId::WATER);

bool isWater(const AiContext& context, int x, int y, int z) {
    if (!context.getBlockId) return false;
    return context.getBlockId(x, y, z) == WATER_ID;
}

bool isSolid(const AiContext& context, int x, int y, int z) {
    if (!context.getBlockId) return false;
    return block::Blocks::fromRawId(context.getBlockId(x, y, z)).solid;
}

// Like TargetFinder.method_6372: lift the position above any solid blocks.
void riseAboveSolids(const AiContext& context, Math::Vec3d& pos) {
    if (!context.getBlockId) return;
    int bx = static_cast<int>(std::floor(pos.x));
    int by = static_cast<int>(std::floor(pos.y));
    int bz = static_cast<int>(std::floor(pos.z));
    int guard = 0;
    while (by < 250 && isSolid(context, bx, by, bz) && guard++ < 256) ++by;
    if (guard > 0) pos.y = static_cast<double>(by);
}

bool tryCandidate(PassiveAnimalEntity& mob, const AiContext& context,
                  const Math::Vec3d& candidate, bool rejectWater,
                  Math::Vec3d& result) {
    Math::Vec3d pos = candidate;
    riseAboveSolids(context, pos);
    if (pos.y < 1.0 || pos.y > 250.0) return false;
    if (rejectWater &&
        (isWater(context, static_cast<int>(std::floor(pos.x)),
                 static_cast<int>(std::floor(pos.y)),
                 static_cast<int>(std::floor(pos.z))) ||
         isWater(context, static_cast<int>(std::floor(pos.x)),
                 static_cast<int>(std::floor(pos.y)) - 1,
                 static_cast<int>(std::floor(pos.z))))) {
        return false;
    }
    const Math::Box bounds = mob.getBoundingBox();
    const double width = bounds.x2 - bounds.x1;
    const double height = bounds.y2 - bounds.y1;
    if (!isValidPosition(context, pos.x, pos.y, pos.z, width, height, rejectWater)) {
        return false;
    }
    result = pos;
    return true;
}

std::optional<Math::Vec3d> findTargetInternal(PassiveAnimalEntity& mob,
                                              const AiContext& context,
                                              int maxHorizontalDistance,
                                              int maxVerticalDistance,
                                              bool requireGround) {
    if (!context.collides) return std::nullopt;
    Math::Vec3d result;
    for (int attempt = 0; attempt < 10; ++attempt) {
        const int dx = mob.nextInt(2 * maxHorizontalDistance + 1) - maxHorizontalDistance;
        const int dy = mob.nextInt(2 * maxVerticalDistance + 1) - maxVerticalDistance;
        const int dz = mob.nextInt(2 * maxHorizontalDistance + 1) - maxHorizontalDistance;
        const Math::Vec3d candidate(mob.getX() + dx, mob.getY() + dy, mob.getZ() + dz);
        if (tryCandidate(mob, context, candidate, true, result)) return result;
        (void)requireGround;
    }
    return std::nullopt;
}

} // namespace

std::optional<Math::Vec3d> findTarget(PassiveAnimalEntity& mob,
                                      const AiContext& context,
                                      int maxHorizontalDistance,
                                      int maxVerticalDistance) {
    return findTargetInternal(mob, context, maxHorizontalDistance,
                              maxVerticalDistance, false);
}

std::optional<Math::Vec3d> findGroundTarget(PassiveAnimalEntity& mob,
                                            const AiContext& context,
                                            int maxHorizontalDistance,
                                            int maxVerticalDistance) {
    return findTargetInternal(mob, context, maxHorizontalDistance,
                              maxVerticalDistance, true);
}

bool isValidPosition(const AiContext& context, double x, double y, double z,
                     double width, double height, bool rejectWater) {
    if (!context.collides) return false;
    const Math::Box feet(x - width * 0.5, y, z - width * 0.5,
                         x + width * 0.5, y + height, z + width * 0.5);
    if (context.collides(feet)) return false;
    // Require ground support: something solid directly below the feet.
    if (!context.collides(feet.offset(0.0, -1.0, 0.0))) return false;
    if (rejectWater && context.getBlockId) {
        const int bx = static_cast<int>(std::floor(x));
        const int by = static_cast<int>(std::floor(y));
        const int bz = static_cast<int>(std::floor(z));
        if (context.getBlockId(bx, by, bz) == WATER_ID ||
            context.getBlockId(bx, by - 1, bz) == WATER_ID) {
            return false;
        }
    }
    (void)AIR_ID;
    return true;
}

} // namespace entity::ai
