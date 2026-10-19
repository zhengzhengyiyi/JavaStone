#include "util/math/Vec3d.h"
#include <cmath>

namespace util {
namespace math {

Vec3d Vec3d::add(Vec3d other) const {
    return Vec3d(x + other.x, y + other.y, z + other.z);
}

Vec3d Vec3d::subtract(Vec3d other) const {
    return Vec3d(x - other.x, y - other.y, z - other.z);
}

Vec3d Vec3d::multiply(double scalar) const {
    return Vec3d(x * scalar, y * scalar, z * scalar);
}

Vec3d Vec3d::scale(double scalar) const {
    return multiply(scalar);
}

double Vec3d::dot(Vec3d other) const {
    return x * other.x + y * other.y + z * other.z;
}

Vec3d Vec3d::cross(Vec3d other) const {
    return Vec3d(
        y * other.z - z * other.y,
        z * other.x - x * other.z,
        x * other.y - y * other.x
    );
}

double Vec3d::length() const {
    return std::sqrt(x * x + y * y + z * z);
}

double Vec3d::lengthSquared() const {
    return x * x + y * y + z * z;
}

Vec3d Vec3d::normalize() const {
    double len = length();
    if (len > 0.0) {
        return multiply(1.0 / len);
    }
    return Vec3d();
}

double Vec3d::distanceTo(Vec3d other) const {
    return subtract(other).length();
}

double Vec3d::distanceSquared(Vec3d other) const {
    return subtract(other).lengthSquared();
}

bool Vec3d::equals(Vec3d other) const {
    return x == other.x && y == other.y && z == other.z;
}

} // namespace math
} // namespace util
