#pragma once

#include <cstdint>

namespace world {
namespace gen {

/**
 * ProbabilityConfig is a simple config with a probability value.
 * This mirrors the Java ProbabilityConfig class from Minecraft.
 */
class ProbabilityConfig {
public:
    float probability;

    ProbabilityConfig(float probability) : probability(probability) {}

    // Dynamic<T> serialize(DynamicOps<T> ops); // Commented out - Dynamic not implemented
    // static ProbabilityConfig deserialize(Dynamic<T> dynamic); // Commented out - Dynamic not implemented
};

} // namespace gen
} // namespace world
