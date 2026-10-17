#include "util/math/BlockPos.h"

#include <algorithm>
#include <cmath>

namespace Math {
namespace {

constexpr int SIZE_BITS_X = 26;
constexpr int SIZE_BITS_Y = 12;
constexpr int SIZE_BITS_Z = 26;
constexpr int BIT_SHIFT_Z = SIZE_BITS_Y;
constexpr int BIT_SHIFT_X = SIZE_BITS_Y + SIZE_BITS_Z;
constexpr std::uint64_t BITS_X = (std::uint64_t{1} << SIZE_BITS_X) - 1;
constexpr std::uint64_t BITS_Y = (std::uint64_t{1} << SIZE_BITS_Y) - 1;
constexpr std::uint64_t BITS_Z = (std::uint64_t{1} << SIZE_BITS_Z) - 1;

int floorToInt(double value) {
	return static_cast<int>(std::floor(value));
}

void directionOffset(Direction direction, int& x, int& y, int& z) {
	x = 0;
	y = 0;
	z = 0;
	switch (direction) {
	case Direction::DOWN:  y = -1; break;
	case Direction::UP:    y = 1; break;
	case Direction::NORTH: z = -1; break;
	case Direction::SOUTH: z = 1; break;
	case Direction::WEST:  x = -1; break;
	case Direction::EAST:  x = 1; break;
	}
}

}

const BlockPos BlockPos::ORIGIN(0, 0, 0);

Vec3i::Vec3i(int x, int y, int z) : x_(x), y_(y), z_(z) {}

int Vec3i::getX() const { return x_; }
int Vec3i::getY() const { return y_; }
int Vec3i::getZ() const { return z_; }

Vec3i Vec3i::crossProduct(const Vec3i& pos) const {
	return Vec3i(y_ * pos.getZ() - z_ * pos.getY(),
				 z_ * pos.getX() - x_ * pos.getZ(),
				 x_ * pos.getY() - y_ * pos.getX());
}

BlockPos::BlockPos() : BlockPos(0, 0, 0) {}
BlockPos::BlockPos(int x, int y, int z) : Vec3i(x, y, z) {}
BlockPos::BlockPos(double x, double y, double z)
	: BlockPos(floorToInt(x), floorToInt(y), floorToInt(z)) {}
BlockPos::BlockPos(const Vec3i& pos)
	: BlockPos(pos.getX(), pos.getY(), pos.getZ()) {}

std::int64_t BlockPos::offset(std::int64_t value, Direction direction) {
	int x, y, z;
	directionOffset(direction, x, y, z);
	return add(value, x, y, z);
}

std::int64_t BlockPos::add(std::int64_t value, int x, int y, int z) {
	return asLong(unpackLongX(value) + x,
				  unpackLongY(value) + y,
				  unpackLongZ(value) + z);
}

int BlockPos::unpackLongX(std::int64_t value) {
	const auto bits = (static_cast<std::uint64_t>(value) >> BIT_SHIFT_X) & BITS_X;
	return static_cast<int>((bits ^ (std::uint64_t{1} << (SIZE_BITS_X - 1))) -
							(std::uint64_t{1} << (SIZE_BITS_X - 1)));
}

int BlockPos::unpackLongY(std::int64_t value) {
	const auto bits = static_cast<std::uint64_t>(value) & BITS_Y;
	return static_cast<int>((bits ^ (std::uint64_t{1} << (SIZE_BITS_Y - 1))) -
							(std::uint64_t{1} << (SIZE_BITS_Y - 1)));
}

int BlockPos::unpackLongZ(std::int64_t value) {
	const auto bits = (static_cast<std::uint64_t>(value) >> BIT_SHIFT_Z) & BITS_Z;
	return static_cast<int>((bits ^ (std::uint64_t{1} << (SIZE_BITS_Z - 1))) -
							(std::uint64_t{1} << (SIZE_BITS_Z - 1)));
}

BlockPos BlockPos::fromLong(std::int64_t value) {
	return BlockPos(unpackLongX(value), unpackLongY(value), unpackLongZ(value));
}

std::int64_t BlockPos::asLong(int x, int y, int z) {
	std::uint64_t packed = (static_cast<std::uint64_t>(x) & BITS_X) << BIT_SHIFT_X;
	packed |= static_cast<std::uint64_t>(y) & BITS_Y;
	packed |= (static_cast<std::uint64_t>(z) & BITS_Z) << BIT_SHIFT_Z;
	return static_cast<std::int64_t>(packed);
}

std::int64_t BlockPos::removeChunkSectionLocalY(std::int64_t value) {
	return value & static_cast<std::int64_t>(0xFFFFFFFFFFFFFFF0ULL);
}

std::int64_t BlockPos::asLong() const { return asLong(getX(), getY(), getZ()); }

BlockPos BlockPos::add(double x, double y, double z) const {
	if (x == 0.0 && y == 0.0 && z == 0.0) return *this;
	return BlockPos(getX() + x, getY() + y, getZ() + z);
}

BlockPos BlockPos::add(int x, int y, int z) const {
	if (x == 0 && y == 0 && z == 0) return *this;
	return BlockPos(getX() + x, getY() + y, getZ() + z);
}

BlockPos BlockPos::add(const Vec3i& pos) const {
	return add(pos.getX(), pos.getY(), pos.getZ());
}

BlockPos BlockPos::subtract(const Vec3i& pos) const {
	return add(-pos.getX(), -pos.getY(), -pos.getZ());
}

BlockPos BlockPos::up() const { return up(1); }
BlockPos BlockPos::up(int distance) const { return offset(Direction::UP, distance); }
BlockPos BlockPos::down() const { return down(1); }
BlockPos BlockPos::down(int distance) const { return offset(Direction::DOWN, distance); }
BlockPos BlockPos::north() const { return north(1); }
BlockPos BlockPos::north(int distance) const { return offset(Direction::NORTH, distance); }
BlockPos BlockPos::south() const { return south(1); }
BlockPos BlockPos::south(int distance) const { return offset(Direction::SOUTH, distance); }
BlockPos BlockPos::west() const { return west(1); }
BlockPos BlockPos::west(int distance) const { return offset(Direction::WEST, distance); }
BlockPos BlockPos::east() const { return east(1); }
BlockPos BlockPos::east(int distance) const { return offset(Direction::EAST, distance); }
BlockPos BlockPos::offset(Direction direction) const { return offset(direction, 1); }

BlockPos BlockPos::offset(Direction direction, int distance) const {
	if (distance == 0) return *this;
	int x, y, z;
	directionOffset(direction, x, y, z);
	return BlockPos(getX() + x * distance,
					getY() + y * distance,
					getZ() + z * distance);
}

BlockPos BlockPos::rotate(BlockRotation rotation) const {
	switch (rotation) {
	case BlockRotation::CLOCKWISE_90: return BlockPos(-getZ(), getY(), getX());
	case BlockRotation::CLOCKWISE_180: return BlockPos(-getX(), getY(), -getZ());
	case BlockRotation::COUNTERCLOCKWISE_90: return BlockPos(getZ(), getY(), -getX());
	case BlockRotation::NONE: default: return *this;
	}
}

BlockPos BlockPos::crossProduct(const Vec3i& pos) const {
	return BlockPos(getY() * pos.getZ() - getZ() * pos.getY(),
					getZ() * pos.getX() - getX() * pos.getZ(),
					getX() * pos.getY() - getY() * pos.getX());
}

BlockPos BlockPos::toImmutable() const { return BlockPos(*this); }

std::vector<BlockPos> BlockPos::iterate(const BlockPos& pos1, const BlockPos& pos2) {
	return iterate(std::min(pos1.getX(), pos2.getX()),
				   std::min(pos1.getY(), pos2.getY()),
				   std::min(pos1.getZ(), pos2.getZ()),
				   std::max(pos1.getX(), pos2.getX()),
				   std::max(pos1.getY(), pos2.getY()),
				   std::max(pos1.getZ(), pos2.getZ()));
}

std::vector<BlockPos> BlockPos::iterate(int minX, int minY, int minZ,
										int maxX, int maxY, int maxZ) {
	std::vector<BlockPos> positions;
	for (int y = minY; y <= maxY; ++y) {
		for (int z = minZ; z <= maxZ; ++z) {
			for (int x = minX; x <= maxX; ++x) {
				positions.emplace_back(x, y, z);
			}
		}
	}
	return positions;
}

BlockPos::Mutable::Mutable() : Mutable(0, 0, 0) {}
BlockPos::Mutable::Mutable(const BlockPos& pos)
	: Mutable(pos.getX(), pos.getY(), pos.getZ()) {}
BlockPos::Mutable::Mutable(int x, int y, int z)
	: BlockPos(0, 0, 0), mutableX_(x), mutableY_(y), mutableZ_(z) {}
BlockPos::Mutable::Mutable(double x, double y, double z)
	: Mutable(floorToInt(x), floorToInt(y), floorToInt(z)) {}

int BlockPos::Mutable::getX() const { return mutableX_; }
int BlockPos::Mutable::getY() const { return mutableY_; }
int BlockPos::Mutable::getZ() const { return mutableZ_; }

BlockPos::Mutable& BlockPos::Mutable::set(int x, int y, int z) {
	mutableX_ = x;
	mutableY_ = y;
	mutableZ_ = z;
	return *this;
}

BlockPos::Mutable& BlockPos::Mutable::set(double x, double y, double z) {
	return set(floorToInt(x), floorToInt(y), floorToInt(z));
}

BlockPos::Mutable& BlockPos::Mutable::set(const Vec3i& pos) {
	return set(pos.getX(), pos.getY(), pos.getZ());
}

BlockPos::Mutable& BlockPos::Mutable::set(std::int64_t packedPos) {
	return set(unpackLongX(packedPos), unpackLongY(packedPos), unpackLongZ(packedPos));
}

BlockPos::Mutable& BlockPos::Mutable::setOffset(Direction direction) {
	return setOffset(direction, 1);
}

BlockPos::Mutable& BlockPos::Mutable::setOffset(Direction direction, int distance) {
	int x, y, z;
	directionOffset(direction, x, y, z);
	return set(mutableX_ + x * distance,
			   mutableY_ + y * distance,
			   mutableZ_ + z * distance);
}

BlockPos::Mutable& BlockPos::Mutable::setOffset(int x, int y, int z) {
	return set(mutableX_ + x, mutableY_ + y, mutableZ_ + z);
}

void BlockPos::Mutable::setX(int x) { mutableX_ = x; }
void BlockPos::Mutable::setY(int y) { mutableY_ = y; }
void BlockPos::Mutable::setZ(int z) { mutableZ_ = z; }
BlockPos BlockPos::Mutable::toImmutable() const { return BlockPos(getX(), getY(), getZ()); }

}
