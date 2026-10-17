#pragma once

#include "util/math/BlockPos.h"

#include <optional>
#include <string>
#include <vector>

namespace Math {

struct Vec3d {
    double x;
    double y;
    double z;

    Vec3d(double x = 0.0, double y = 0.0, double z = 0.0);
    Vec3d add(double x, double y, double z) const;
};

enum class Axis {
    X,
    Y,
    Z
};

struct BlockBox {
    int minX;
    int minY;
    int minZ;
    int maxX;
    int maxY;
    int maxZ;
};

struct BlockHitResult {
    Vec3d position;
    Direction side;
    BlockPos blockPos;
    bool inside;
};

class Box {
public:
    const double x1;
    const double y1;
    const double z1;
    const double x2;
    const double y2;
    const double z2;

    Box(double x1, double y1, double z1, double x2, double y2, double z2);
    explicit Box(const BlockPos& blockPos);
    Box(const BlockPos& pos1, const BlockPos& pos2);
    Box(const Vec3d& pos1, const Vec3d& pos2);

    static Box from(const BlockBox& blockBox);

    double getMin(Axis axis) const;
    double getMax(Axis axis) const;
    bool operator==(const Box& other) const;
    bool operator!=(const Box& other) const;
    std::size_t hashCode() const;

    Box shrink(double x, double y, double z) const;
    Box stretch(const Vec3d& scale) const;
    Box stretch(double x, double y, double z) const;
    Box expand(double x, double y, double z) const;
    Box expand(double value) const;
    Box intersection(const Box& box) const;
    Box unite(const Box& box) const;
    Box offset(double x, double y, double z) const;
    Box offset(const BlockPos& blockPos) const;
    Box offset(const Vec3d& vec) const;

    bool intersects(const Box& box) const;
    bool intersects(double minX, double minY, double minZ,
                    double maxX, double maxY, double maxZ) const;
    bool intersects(const Vec3d& from, const Vec3d& to) const;
    bool contains(const Vec3d& vec) const;
    bool contains(double x, double y, double z) const;

    double getAverageSideLength() const;
    double getXLength() const;
    double getYLength() const;
    double getZLength() const;
    Box contract(double value) const;
    std::optional<Vec3d> rayTrace(const Vec3d& min, const Vec3d& max) const;
    static std::optional<BlockHitResult> rayTrace(const std::vector<Box>& boxes,
                                                   const Vec3d& from,
                                                   const Vec3d& to,
                                                   const BlockPos& pos);
    std::string toString() const;
    bool isValid() const;
    Vec3d getCenter() const;
};

}
