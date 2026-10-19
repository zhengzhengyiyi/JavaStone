#pragma once

#include "util/hit/HitResult.h"
#include "util/math/Direction.h"
#include "util/math/BlockPos.h"

namespace util {
namespace hit {

/**
 * BlockHitResult represents a hit result on a block.
 */
class BlockHitResult : public HitResult {
public:
    BlockHitResult(util::math::Vec3d pos, util::math::Direction side, Math::BlockPos blockPos, bool miss);

    util::math::Direction getSide() const;
    Math::BlockPos getBlockPos() const;
    bool isMiss() const;

    static BlockHitResult miss(util::math::Vec3d pos);

private:
    util::math::Direction side_;
    Math::BlockPos blockPos_;
    bool miss_;
};

} // namespace hit
} // namespace util
