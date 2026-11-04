#pragma once

#include "util/math/BlockPos.h"
#include "util/math/Direction.h"
#include <memory>

namespace world::structure {
namespace pool {

class JigsawJunction {
public:
    int sourceX;
    int sourceY;
    int sourceZ;
    util::math::Direction facing;
    int targetX;
    int targetY;
    int targetZ;

    JigsawJunction(int sourceX, int sourceY, int sourceZ, util::math::Direction facing,
                   int targetX, int targetY, int targetZ);

    bool operator==(const JigsawJunction& other) const;
    int hashCode() const;
};

} // namespace pool
} // namespace world::structure
