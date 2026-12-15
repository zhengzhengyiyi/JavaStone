#include "world/structure/rule/LinearPosRuleTest.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <random>

namespace world::structure {
namespace rule {

namespace {

// Java MathHelper.getLerpProgress(value, min, max) — clamped to [0,1].
float lerpProgress(float value, int min, int max) {
    if (max <= min) return value <= min ? 0.0f : 1.0f;
    return std::clamp((value - static_cast<float>(min)) /
                          static_cast<float>(max - min),
                      0.0f, 1.0f);
}

// Java MathHelper.clampedLerp(delta, start, end).
float clampedLerp(float delta, float start, float end) {
    return start + std::clamp(delta, 0.0f, 1.0f) * (end - start);
}

int manhattanDistance(const Math::BlockPos& a, const Math::BlockPos& b) {
    return std::abs(a.getX() - b.getX()) + std::abs(a.getY() - b.getY()) +
           std::abs(a.getZ() - b.getZ());
}

} // namespace

LinearPosRuleTest::LinearPosRuleTest(float minChance, float maxChance,
                                     int minDistance, int maxDistance)
    : minChance(minChance), maxChance(maxChance),
      minDistance(minDistance), maxDistance(maxDistance) {
    if (minDistance >= maxDistance) {
        throw std::invalid_argument("Invalid range: [" +
                                    std::to_string(minDistance) + "," +
                                    std::to_string(maxDistance) + "]");
    }
}

bool LinearPosRuleTest::test(const Math::BlockPos& pos,
                             const Math::BlockPos& pos2,
                             const Math::BlockPos& pos3,
                             std::mt19937& random) {
    const int distance = manhattanDistance(pos2, pos3);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    const float chance = clampedLerp(
        lerpProgress(static_cast<float>(distance), minDistance, maxDistance),
        minChance, maxChance);
    return static_cast<double>(dist(random)) <= static_cast<double>(chance);
}

} // namespace rule
} // namespace world::structure
