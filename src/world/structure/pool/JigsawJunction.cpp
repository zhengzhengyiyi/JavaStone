#include "world/structure/pool/JigsawJunction.h"

namespace world::structure {
namespace pool {

JigsawJunction::JigsawJunction(int sourceX, int sourceY, int sourceZ, util::math::Direction facing,
                               int targetX, int targetY, int targetZ)
    : sourceX(sourceX), sourceY(sourceY), sourceZ(sourceZ), facing(facing),
      targetX(targetX), targetY(targetY), targetZ(targetZ) {}

bool JigsawJunction::operator==(const JigsawJunction& other) const {
    return sourceX == other.sourceX && sourceY == other.sourceY && sourceZ == other.sourceZ &&
           facing == other.facing && targetX == other.targetX && targetY == other.targetY &&
           targetZ == other.targetZ;
}

int JigsawJunction::hashCode() const {
    int result = sourceX;
    result = 31 * result + sourceY;
    result = 31 * result + sourceZ;
    result = 31 * result + static_cast<int>(facing);
    result = 31 * result + targetX;
    result = 31 * result + targetY;
    result = 31 * result + targetZ;
    return result;
}

} // namespace pool
} // namespace world::structure
