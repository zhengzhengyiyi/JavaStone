#pragma once

#include "block/BlockState.h"

#include <memory>
#include <random>

namespace world::structure {
namespace rule {

class RuleTestType;

class RuleTest {
public:
    virtual ~RuleTest() = default;

    virtual bool test(const block::BlockState& state, std::mt19937& random) = 0;

    virtual std::shared_ptr<RuleTestType> getType() = 0;
};

} // namespace rule
} // namespace world::structure
