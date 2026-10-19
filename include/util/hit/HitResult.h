#pragma once

#include "util/math/Vec3d.h"
#include "util/math/BlockPos.h"

namespace util {
namespace hit {

/**
 * Type represents the type of hit result.
 */
enum class Type {
    MISS,
    BLOCK,
    ENTITY
};

/**
 * HitResult represents the result of a raycast or hit test.
 */
class HitResult {
public:
    HitResult(Type type, util::math::Vec3d pos);
    virtual ~HitResult() = default;

    Type getType() const;
    util::math::Vec3d getPos() const;

    virtual bool isMiss() const;
    bool isBlock() const;
    bool isEntity() const;

    double distanceTo(util::math::Vec3d origin) const;

protected:
    Type type_;
    util::math::Vec3d pos_;
};

} // namespace hit
} // namespace util
