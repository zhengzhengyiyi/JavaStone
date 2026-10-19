#pragma once

#include <cmath>

namespace util {
namespace math {

/**
 * Vec3d represents a 3D vector with double precision.
 */
class Vec3d {
public:
    double x, y, z;

    Vec3d() : x(0.0), y(0.0), z(0.0) {}
    Vec3d(double x, double y, double z) : x(x), y(y), z(z) {}

    Vec3d add(Vec3d other) const;
    Vec3d subtract(Vec3d other) const;
    Vec3d multiply(double scalar) const;
    Vec3d scale(double scalar) const;
    double dot(Vec3d other) const;
    Vec3d cross(Vec3d other) const;
    double length() const;
    double lengthSquared() const;
    Vec3d normalize() const;
    double distanceTo(Vec3d other) const;
    double distanceSquared(Vec3d other) const;
    bool equals(Vec3d other) const;

    Vec3d operator+(Vec3d other) const { return add(other); }
    Vec3d operator-(Vec3d other) const { return subtract(other); }
    Vec3d operator*(double scalar) const { return multiply(scalar); }
    bool operator==(Vec3d other) const { return equals(other); }
    bool operator!=(Vec3d other) const { return !equals(other); }
};

} // namespace math
} // namespace util
