#include "util/hit/BlockHitResult.h"

namespace util {
namespace hit {

BlockHitResult::BlockHitResult(util::math::Vec3d pos, util::math::Direction side, Math::BlockPos blockPos, bool miss)
    : HitResult(miss ? Type::MISS : Type::BLOCK, pos), side_(side), blockPos_(blockPos), miss_(miss) {}

util::math::Direction BlockHitResult::getSide() const {
    return side_;
}

Math::BlockPos BlockHitResult::getBlockPos() const {
    return blockPos_;
}

bool BlockHitResult::isMiss() const {
    return miss_;
}

BlockHitResult BlockHitResult::miss(util::math::Vec3d pos) {
    return BlockHitResult(pos, util::math::Direction::UP, Math::BlockPos(), true);
}

} // namespace hit
} // namespace util
