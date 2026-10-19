#include "util/hit/HitResult.h"

namespace util {
namespace hit {

HitResult::HitResult(Type type, util::math::Vec3d pos) : type_(type), pos_(pos) {}

Type HitResult::getType() const {
    return type_;
}

util::math::Vec3d HitResult::getPos() const {
    return pos_;
}

bool HitResult::isMiss() const {
    return type_ == Type::MISS;
}

bool HitResult::isBlock() const {
    return type_ == Type::BLOCK;
}

bool HitResult::isEntity() const {
    return type_ == Type::ENTITY;
}

double HitResult::distanceTo(util::math::Vec3d origin) const {
    return pos_.distanceTo(origin);
}

} // namespace hit
} // namespace util
