#include "world/structure/rule/AxisAlignedLinearPosRuleTest.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <random>

namespace world::structure {
namespace rule {

namespace {

float lerpProgress(float value, int min, int max) {
    if (max <= min) return value <= min ? 0.0f : 1.0f;
    return std::clamp((value - static_cast<float>(min)) /
                          static_cast<float>(max - min),
                      0.0f, 1.0f);
}

float clampedLerp(float delta, float start, float end) {
    return start + std::clamp(delta, 0.0f, 1.0f) * (end - start);
}

} // namespace

AxisAlignedLinearPosRuleTest::AxisAlignedLinearPosRuleTest(
    float minChance, float maxChance, int minDistance, int maxDistance,
    Axis axis)
    : minChance(minChance), maxChance(maxChance),
      minDistance(minDistance), maxDistance(maxDistance), axis(axis) {
    if (minDistance >= maxDistance) {
        throw std::invalid_argument("Invalid range: [" +
                                    std::to_string(minDistance) + "," +
                                    std::to_string(maxDistance) + "]");
    }
}

bool AxisAlignedLinearPosRuleTest::test(const Math::BlockPos& pos,
                                        const Math::BlockPos& pos2,
                                        const Math::BlockPos& pos3,
                                        std::mt19937& random) {
    // Java: |delta axis component| of (pos2 - pos3); the positive
    // direction offset is always 1 for the chosen axis, so this reduces
    // to the absolute per-axis delta.
    const int distance =
        axis == Axis::X ? std::abs(pos2.getX() - pos3.getX())
        : axis == Axis::Y ? std::abs(pos2.getY() - pos3.getY())
                          : std::abs(pos2.getZ() - pos3.getZ());
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    const float chance = clampedLerp(
        lerpProgress(static_cast<float>(distance), minDistance, maxDistance),
        minChance, maxChance);
    return static_cast<double>(dist(random)) <= static_cast<double>(chance);
}

} // namespace rule
} // namespace world::structure
