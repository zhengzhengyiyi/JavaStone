#pragma once

#include <cstdint>
#include <vector>

namespace Math {

class Vec3i {
public:
    Vec3i(int x = 0, int y = 0, int z = 0);
    virtual ~Vec3i() = default;

    virtual int getX() const;
    virtual int getY() const;
    virtual int getZ() const;
    Vec3i crossProduct(const Vec3i& pos) const;

protected:
    int x_;
    int y_;
    int z_;
};

enum class Direction {
    DOWN,
    UP,
    NORTH,
    SOUTH,
    WEST,
    EAST
};

enum class BlockRotation {
    NONE,
    CLOCKWISE_90,
    CLOCKWISE_180,
    COUNTERCLOCKWISE_90
};

class BlockPos : public Vec3i {
public:
    static const BlockPos ORIGIN;

    int x;
    int y;
    int z;

    BlockPos();
    BlockPos(int x, int y, int z);
    BlockPos(double x, double y, double z);
    explicit BlockPos(const Vec3i& pos);
    ~BlockPos() override = default;

    static std::int64_t offset(std::int64_t value, Direction direction);
    static std::int64_t add(std::int64_t value, int x, int y, int z);
    static int unpackLongX(std::int64_t value);
    static int unpackLongY(std::int64_t value);
    static int unpackLongZ(std::int64_t value);
    static BlockPos fromLong(std::int64_t value);
    static std::int64_t asLong(int x, int y, int z);
    static std::int64_t removeChunkSectionLocalY(std::int64_t value);

    std::int64_t asLong() const;
    BlockPos add(double x, double y, double z) const;
    BlockPos add(int x, int y, int z) const;
    BlockPos add(const Vec3i& pos) const;
    BlockPos subtract(const Vec3i& pos) const;

    BlockPos up() const;
    BlockPos up(int distance) const;
    BlockPos down() const;
    BlockPos down(int distance) const;
    BlockPos north() const;
    BlockPos north(int distance) const;
    BlockPos south() const;
    BlockPos south(int distance) const;
    BlockPos west() const;
    BlockPos west(int distance) const;
    BlockPos east() const;
    BlockPos east(int distance) const;
    BlockPos offset(Direction direction) const;
    BlockPos offset(Direction direction, int distance) const;
    BlockPos rotate(BlockRotation rotation) const;
    BlockPos crossProduct(const Vec3i& pos) const;
    BlockPos toImmutable() const;

    static std::vector<BlockPos> iterate(const BlockPos& pos1, const BlockPos& pos2);
    static std::vector<BlockPos> iterate(int minX, int minY, int minZ,
                                         int maxX, int maxY, int maxZ);

    class Mutable;
};

class BlockPos::Mutable : public BlockPos {
public:
    Mutable();
    explicit Mutable(const BlockPos& pos);
    Mutable(int x, int y, int z);
    Mutable(double x, double y, double z);

    int getX() const override;
    int getY() const override;
    int getZ() const override;

    Mutable& set(int x, int y, int z);
    Mutable& set(double x, double y, double z);
    Mutable& set(const Vec3i& pos);
    Mutable& set(std::int64_t packedPos);
    Mutable& setOffset(Direction direction);
    Mutable& setOffset(Direction direction, int distance);
    Mutable& setOffset(int x, int y, int z);
    void setX(int x);
    void setY(int y);
    void setZ(int z);
    BlockPos toImmutable() const;

private:
    int mutableX_;
    int mutableY_;
    int mutableZ_;
};

}
