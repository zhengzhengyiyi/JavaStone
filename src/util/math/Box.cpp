#include "util/math/Box.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <sstream>
#include <iostream>

using namespace std;

namespace Math {
namespace {

constexpr double TRACE_EPSILON = 1.0E-7;

struct RayIntersection {
    double distance;
    Direction side;
};

std::optional<RayIntersection> traceBox(const Box& box, const Vec3d& start,
                                        double dx, double dy, double dz,
                                        double maxDistance) {
    std::optional<RayIntersection> closest;
    auto testSide = [&](double delta, double plane, double startAxis,
                        double deltaA, double startA, double minA, double maxA,
                        double deltaB, double startB, double minB, double maxB,
                        Direction side) {
        if (std::abs(delta) <= TRACE_EPSILON) {
            return;
        }
        const double distance = (plane - startAxis) / delta;
        const double hitA = startA + distance * deltaA;
        const double hitB = startB + distance * deltaB;
        const double limit = closest ? closest->distance : maxDistance;
        if (distance > 0.0 && distance < limit &&
            minA - TRACE_EPSILON < hitA && hitA < maxA + TRACE_EPSILON &&
            minB - TRACE_EPSILON < hitB && hitB < maxB + TRACE_EPSILON) {
            closest = RayIntersection{distance, side};
        }
    };

    if (dx > TRACE_EPSILON) {
        testSide(dx, box.x1, start.x, dy, start.y, box.y1, box.y2,
                 dz, start.z, box.z1, box.z2, Direction::WEST);
    } else if (dx < -TRACE_EPSILON) {
        testSide(dx, box.x2, start.x, dy, start.y, box.y1, box.y2,
                 dz, start.z, box.z1, box.z2, Direction::EAST);
    }
    if (dy > TRACE_EPSILON) {
        testSide(dy, box.y1, start.y, dz, start.z, box.z1, box.z2,
                 dx, start.x, box.x1, box.x2, Direction::DOWN);
    } else if (dy < -TRACE_EPSILON) {
        testSide(dy, box.y2, start.y, dz, start.z, box.z1, box.z2,
                 dx, start.x, box.x1, box.x2, Direction::UP);
    }
    if (dz > TRACE_EPSILON) {
        testSide(dz, box.z1, start.z, dx, start.x, box.x1, box.x2,
                 dy, start.y, box.y1, box.y2, Direction::NORTH);
    } else if (dz < -TRACE_EPSILON) {
        testSide(dz, box.z2, start.z, dx, start.x, box.x1, box.x2,
                 dy, start.y, box.y1, box.y2, Direction::SOUTH);
    }
    return closest;
}

}

Vec3d::Vec3d(double x, double y, double z) : x(x), y(y), z(z) {}

Vec3d Vec3d::add(double dx, double dy, double dz) const {
    return Vec3d(x + dx, y + dy, z + dz);
}

Box::Box(double x1, double y1, double z1, double x2, double y2, double z2)
    : x1(std::min(x1, x2)), y1(std::min(y1, y2)), z1(std::min(z1, z2)),
      x2(std::max(x1, x2)), y2(std::max(y1, y2)), z2(std::max(z1, z2)) {}

Box::Box(const BlockPos& pos)
    : Box(pos.getX(), pos.getY(), pos.getZ(),
          pos.getX() + 1.0, pos.getY() + 1.0, pos.getZ() + 1.0) {}

Box::Box(const BlockPos& pos1, const BlockPos& pos2)
    : Box(pos1.getX(), pos1.getY(), pos1.getZ(),
          pos2.getX(), pos2.getY(), pos2.getZ()) {}

Box::Box(const Vec3d& pos1, const Vec3d& pos2)
    : Box(pos1.x, pos1.y, pos1.z, pos2.x, pos2.y, pos2.z) {}

Box Box::from(const BlockBox& blockBox) {
    return Box(blockBox.minX, blockBox.minY, blockBox.minZ,
               blockBox.maxX + 1.0, blockBox.maxY + 1.0, blockBox.maxZ + 1.0);
}

double Box::getMin(Axis axis) const {
    switch (axis) {
    case Axis::X: return x1;
    case Axis::Y: return y1;
    case Axis::Z: return z1;
    }
    return x1;
}

double Box::getMax(Axis axis) const {
    switch (axis) {
    case Axis::X: return x2;
    case Axis::Y: return y2;
    case Axis::Z: return z2;
    }
    return x2;
}

bool Box::operator==(const Box& other) const {
    return x1 == other.x1 && y1 == other.y1 && z1 == other.z1 &&
           x2 == other.x2 && y2 == other.y2 && z2 == other.z2;
}

bool Box::operator!=(const Box& other) const { return !(*this == other); }

std::size_t Box::hashCode() const {
    std::size_t result = std::hash<double>{}(x1);
    const double values[] = {y1, z1, x2, y2, z2};
    for (double value : values) {
        result = 31 * result + std::hash<double>{}(value);
    }
    return result;
}

Box Box::shrink(double x, double y, double z) const {
    double minX = x1, minY = y1, minZ = z1;
    double maxX = x2, maxY = y2, maxZ = z2;
    if (x < 0.0) minX -= x;
    else if (x > 0.0) maxX -= x;
    if (y < 0.0) minY -= y;
    else if (y > 0.0) maxY -= y;
    if (z < 0.0) minZ -= z;
    else if (z > 0.0) maxZ -= z;
    return Box(minX, minY, minZ, maxX, maxY, maxZ);
}

Box Box::stretch(const Vec3d& scale) const {
    return stretch(scale.x, scale.y, scale.z);
}

Box Box::stretch(double x, double y, double z) const {
    double minX = x1, minY = y1, minZ = z1;
    double maxX = x2, maxY = y2, maxZ = z2;
    if (x < 0.0) minX += x;
    else if (x > 0.0) maxX += x;
    if (y < 0.0) minY += y;
    else if (y > 0.0) maxY += y;
    if (z < 0.0) minZ += z;
    else if (z > 0.0) maxZ += z;
    return Box(minX, minY, minZ, maxX, maxY, maxZ);
}

Box Box::expand(double x, double y, double z) const {
    return Box(x1 - x, y1 - y, z1 - z, x2 + x, y2 + y, z2 + z);
}

Box Box::expand(double value) const { return expand(value, value, value); }

Box Box::intersection(const Box& box) const {
    return Box(std::max(x1, box.x1), std::max(y1, box.y1), std::max(z1, box.z1),
               std::min(x2, box.x2), std::min(y2, box.y2), std::min(z2, box.z2));
}

Box Box::unite(const Box& box) const {
    return Box(std::min(x1, box.x1), std::min(y1, box.y1), std::min(z1, box.z1),
               std::max(x2, box.x2), std::max(y2, box.y2), std::max(z2, box.z2));
}

Box Box::offset(double x, double y, double z) const {
    return Box(x1 + x, y1 + y, z1 + z, x2 + x, y2 + y, z2 + z);
}

Box Box::offset(const BlockPos& pos) const {
    return offset(pos.getX(), pos.getY(), pos.getZ());
}

Box Box::offset(const Vec3d& vec) const { return offset(vec.x, vec.y, vec.z); }

bool Box::intersects(const Box& box) const {
    return intersects(box.x1, box.y1, box.z1, box.x2, box.y2, box.z2);
}

bool Box::intersects(double minX, double minY, double minZ,
                     double maxX, double maxY, double maxZ) const {
    return x1 < maxX && x2 > minX && y1 < maxY && y2 > minY &&
           z1 < maxZ && z2 > minZ;
}

bool Box::intersects(const Vec3d& from, const Vec3d& to) const {
    return intersects(std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z),
                      std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z));
}

bool Box::contains(const Vec3d& vec) const { return contains(vec.x, vec.y, vec.z); }

bool Box::contains(double x, double y, double z) const {
    return x >= x1 && x < x2 && y >= y1 && y < y2 && z >= z1 && z < z2;
}

double Box::getAverageSideLength() const {
    return (getXLength() + getYLength() + getZLength()) / 3.0;
}

double Box::getXLength() const { return x2 - x1; }
double Box::getYLength() const { return y2 - y1; }
double Box::getZLength() const { return z2 - z1; }
Box Box::contract(double value) const { return expand(-value); }

std::optional<Vec3d> Box::rayTrace(const Vec3d& min, const Vec3d& max) const {
    const double dx = max.x - min.x;
    const double dy = max.y - min.y;
    const double dz = max.z - min.z;

    // Java ProjectileUtil raycasts a box even when the camera is inside it:
    // the hit is the nearest positive-distance face/exit point. Returning
    // the start point as a hit would collapse distance to zero and can make
    // block/entity comparison behave incorrectly.
    if (contains(min)) {
        double normalizedExit = 1.0;

        if (std::abs(dx) > TRACE_EPSILON) {
            const double t = (dx > 0.0 ? x2 : x1) - min.x;
            const double distance = t / dx;
            if (distance > 0.0 && distance < normalizedExit)
                normalizedExit = distance;
        }
        if (std::abs(dy) > TRACE_EPSILON) {
            const double t = (dy > 0.0 ? y2 : y1) - min.y;
            const double distance = t / dy;
            if (distance > 0.0 && distance < normalizedExit)
                normalizedExit = distance;
        }
        if (std::abs(dz) > TRACE_EPSILON) {
            const double t = (dz > 0.0 ? z2 : z1) - min.z;
            const double distance = t / dz;
            if (distance > 0.0 && distance < normalizedExit)
                normalizedExit = distance;
        }

        return min.add(normalizedExit * dx,
                       normalizedExit * dy,
                       normalizedExit * dz);
    }

    const auto hit = traceBox(*this, min, dx, dy, dz, 1.0);
    if (!hit) return std::nullopt;
    return min.add(hit->distance * dx, hit->distance * dy, hit->distance * dz);
}

std::optional<BlockHitResult> Box::rayTrace(const std::vector<Box>& boxes,
                                            const Vec3d& from,
                                            const Vec3d& to,
                                            const BlockPos& pos) {
    const double dx = to.x - from.x;
    const double dy = to.y - from.y;
    const double dz = to.z - from.z;
    double closestDistance = 1.0;
    std::optional<Direction> closestSide;
    for (const Box& box : boxes) {
        const auto hit = traceBox(box.offset(pos), from, dx, dy, dz, closestDistance);
        if (hit) {
            closestDistance = hit->distance;
            closestSide = hit->side;
        }
    }
    if (!closestSide) return std::nullopt;
    return BlockHitResult{from.add(closestDistance * dx,
                                   closestDistance * dy,
                                   closestDistance * dz),
                          *closestSide, pos, false};
}

std::string Box::toString() const {
    std::ostringstream output;
    output << "box[" << x1 << ", " << y1 << ", " << z1 << "] -> ["
           << x2 << ", " << y2 << ", " << z2 << "]";
    return output.str();
}

bool Box::isValid() const {
    return std::isnan(x1) || std::isnan(y1) || std::isnan(z1) ||
           std::isnan(x2) || std::isnan(y2) || std::isnan(z2);
}

Vec3d Box::getCenter() const {
    return Vec3d((x1 + x2) * 0.5, (y1 + y2) * 0.5, (z1 + z2) * 0.5);
}

}
