#pragma once

#include "entity/ai/AiContext.h"
#include "util/math/Box.h"

#include <optional>

namespace entity {
class PassiveAnimalEntity;
}

namespace entity::ai {

// Mirrors net.minecraft.entity.ai.TargetFinder. Finds a random position near
// the mob that the mob could stand on, used by wander/flee goals.
std::optional<Math::Vec3d> findTarget(PassiveAnimalEntity& mob,
                                      const AiContext& context,
                                      int maxHorizontalDistance,
                                      int maxVerticalDistance);

std::optional<Math::Vec3d> findGroundTarget(PassiveAnimalEntity& mob,
                                            const AiContext& context,
                                            int maxHorizontalDistance,
                                            int maxVerticalDistance);

// Whether a mob-sized box standing at (x, y, z) is a valid move target.
bool isValidPosition(const AiContext& context, double x, double y, double z,
                     double width, double height, bool rejectWater);

} // namespace entity::ai
