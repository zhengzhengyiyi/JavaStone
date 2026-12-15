#pragma once

#include "util/math/BlockPos.h"

#include <memory>
#include <random>

namespace world::structure {
namespace rule {

class PosRuleTestType;

// Mirrors Java's net.minecraft.structure.rule.PosRuleTest: position-based
// predicates evaluated against (template pos, world pos, anchor pos).
class PosRuleTest {
public:
    virtual ~PosRuleTest() = default;

    virtual bool test(const Math::BlockPos& pos, const Math::BlockPos& pos2,
                      const Math::BlockPos& pos3, std::mt19937& random) = 0;

    virtual std::shared_ptr<PosRuleTestType> getType() = 0;
};

} // namespace rule
} // namespace world::structure
