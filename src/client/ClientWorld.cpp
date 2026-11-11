#include "client/ClientWorld.h"

#include "block/Blocks.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace client {
namespace {

constexpr double COLLISION_EPSILON = 1.0e-7;
constexpr double COLLISION_SEPARATION = 1.0e-4;
constexpr double MAX_COLLISION_STEP = 0.2;

}

ClientWorld::ClientWorld(std::shared_ptr<const ::network::WorldSnapshot> snapshot)
    : snapshot_(std::move(snapshot)) {}

void ClientWorld::setSnapshot(std::shared_ptr<const ::network::WorldSnapshot> snapshot) {
    snapshot_ = std::move(snapshot);
}

bool ClientWorld::isSolidBlock(int x, int y, int z) const {
    if (!snapshot_ || !snapshot_->isValid() || y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) {
        return y == 63;
    }

    const int localX = x - snapshot_->originX;
    const int localZ = z - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth) {
        return y == 63;
    }

    if (!snapshot_->loadedChunks.empty()) {
        const std::size_t columns = static_cast<std::size_t>(snapshot_->width / 16);
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * columns + localX / 16;
        if (chunkIndex >= snapshot_->loadedChunks.size() || !snapshot_->loadedChunks[chunkIndex]) {
            return y == 63;
        }
    }

    const std::uint16_t rawId = snapshot_->getBlock(localX, y, localZ);
    return !block::Blocks::collisionShapes(rawId).empty();
}

bool ClientWorld::isWaterBlock(int x, int y, int z) const {
    if (!snapshot_ || !snapshot_->isValid() || y < snapshot_->minY ||
        y >= snapshot_->minY + snapshot_->height) {
        return false;
    }
    const int localX = x - snapshot_->originX;
    const int localZ = z - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 ||
        localZ >= snapshot_->depth) {
        return false;
    }
    if (!snapshot_->loadedChunks.empty()) {
        const std::size_t columns = static_cast<std::size_t>(snapshot_->width / 16);
        const std::size_t chunkIndex =
            static_cast<std::size_t>(localZ / 16) * columns + localX / 16;
        if (chunkIndex >= snapshot_->loadedChunks.size() ||
            !snapshot_->loadedChunks[chunkIndex]) {
            return false;
        }
    }
    const auto& def =
        block::Blocks::fromRawId(snapshot_->getBlock(localX, y, localZ));
    return def.fluid && def.name == "minecraft:water";
}

bool ClientWorld::isWaterAt(double x, double y, double z) const {
    return isWaterBlock(static_cast<int>(std::floor(x)),
                        static_cast<int>(std::floor(y)),
                        static_cast<int>(std::floor(z)));
}

// Java Entity.isTouchingWater: true when the entity's body intersects a
// water block. Sampled at feet, waist and head height like a bounding-box
// fluid check.
bool ClientWorld::isTouchingWater(const Math::Box& box) const {
    const int cx = static_cast<int>(std::floor((box.x1 + box.x2) * 0.5));
    const int cz = static_cast<int>(std::floor((box.z1 + box.z2) * 0.5));
    for (const double dy : {0.1, 0.9, 1.4}) {
        if (isWaterBlock(cx, static_cast<int>(std::floor(box.y1 + dy)), cz))
            return true;
    }
    return false;
}

bool ClientWorld::collides(const Math::Box& box) const {
    const int minX = static_cast<int>(std::floor(box.x1 + COLLISION_EPSILON));
    const int minY = static_cast<int>(std::floor(box.y1 + COLLISION_EPSILON));
    const int minZ = static_cast<int>(std::floor(box.z1 + COLLISION_EPSILON));
    const int maxX = static_cast<int>(std::floor(box.x2 - COLLISION_EPSILON));
    const int maxY = static_cast<int>(std::floor(box.y2 - COLLISION_EPSILON));
    const int maxZ = static_cast<int>(std::floor(box.z2 - COLLISION_EPSILON));

    for (int y = minY; y <= maxY; ++y) {
        for (int z = minZ; z <= maxZ; ++z) {
            for (int x = minX; x <= maxX; ++x) {
                if (!isSolidBlock(x, y, z)) continue;
                const auto& shapes = block::Blocks::collisionShapes(
                    snapshot_->getBlock(x - snapshot_->originX,
                                        y,
                                        z - snapshot_->originZ));
                if (shapes.empty()) {
                    if (box.intersects(x, y, z, x + 1.0, y + 1.0, z + 1.0))
                        return true;
                    continue;
                }
                for (const auto& s : shapes) {
                    if (box.intersects(x + s[0], y + s[1], z + s[2],
                                       x + s[3], y + s[4], z + s[5]))
                        return true;
                }
            }
        }
    }
    return false;
}

bool ClientWorld::doesNotCollide(const Math::Box& box) const {
    return !collides(box);
}

bool ClientWorld::hasSupport(const Math::Box& box, double probeDistance) const {
    return collides(box.offset(0.0, -std::max(probeDistance, COLLISION_SEPARATION), 0.0));
}

double ClientWorld::getGroundSlipperiness(const Math::Box& box) const {
    const int blockX = static_cast<int>(std::floor((box.x1 + box.x2) * 0.5));
    const int blockY = static_cast<int>(std::floor(box.y1 - 1.0));
    const int blockZ = static_cast<int>(std::floor((box.z1 + box.z2) * 0.5));
    if (!snapshot_ || !snapshot_->isValid()) return 0.6;
    const int localX = blockX - snapshot_->originX;
    const int localZ = blockZ - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
        blockY < snapshot_->minY || blockY >= snapshot_->minY + snapshot_->height) return 0.6;
    if (!snapshot_->loadedChunks.empty()) {
        const std::size_t columns = static_cast<std::size_t>(snapshot_->width / 16);
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * columns + localX / 16;
        if (chunkIndex >= snapshot_->loadedChunks.size() || !snapshot_->loadedChunks[chunkIndex]) return 0.6;
    }
    return block::Blocks::fromRawId(snapshot_->getBlock(localX, blockY, localZ)).slipperiness;
}

Math::Vec3d ClientWorld::adjustMovementForSneaking(const Math::Box& box,
                                                    const Math::Vec3d& movement,
                                                    double stepHeight) const {
    double x = movement.x;
    double z = movement.z;
    constexpr double reduction = 0.05;
    const auto unsupported = [&](double offsetX, double offsetZ) {
        return doesNotCollide(box.offset(offsetX, -stepHeight, offsetZ));
    };
    while (x != 0.0 && unsupported(x, 0.0)) {
        if (std::abs(x) <= reduction) x = 0.0;
        else x += x > 0.0 ? -reduction : reduction;
    }
    while (z != 0.0 && unsupported(0.0, z)) {
        if (std::abs(z) <= reduction) z = 0.0;
        else z += z > 0.0 ? -reduction : reduction;
    }
    while (x != 0.0 && z != 0.0 && unsupported(x, z)) {
        if (std::abs(x) <= reduction) x = 0.0;
        else x += x > 0.0 ? -reduction : reduction;
        if (std::abs(z) <= reduction) z = 0.0;
        else z += z > 0.0 ? -reduction : reduction;
    }
    return {x, movement.y, z};
}

ClientWorld::MoveResult ClientWorld::move(const Math::Box& box, const Math::Vec3d& movement) const {
    MoveResult result;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetZ = 0.0;
    if (collides(box)) {
        const int minX = static_cast<int>(std::floor(box.x1 + COLLISION_EPSILON));
        const int minY = static_cast<int>(std::floor(box.y1 + COLLISION_EPSILON));
        const int minZ = static_cast<int>(std::floor(box.z1 + COLLISION_EPSILON));
        const int maxX = static_cast<int>(std::floor(box.x2 - COLLISION_EPSILON));
        const int maxY = static_cast<int>(std::floor(box.y2 - COLLISION_EPSILON));
        const int maxZ = static_cast<int>(std::floor(box.z2 - COLLISION_EPSILON));
        int firstSolidX = maxX;
        int firstSolidZ = maxZ;
        int lastSolidX = minX;
        int lastSolidZ = minZ;
        int highestSolidY = minY;

        for (int y = minY; y <= maxY; ++y) {
            for (int z = minZ; z <= maxZ; ++z) {
                for (int x = minX; x <= maxX; ++x) {
                    if (!isSolidBlock(x, y, z)) continue;
                    const auto& shapes = block::Blocks::collisionShapes(
                        snapshot_->getBlock(x - snapshot_->originX,
                                            y,
                                            z - snapshot_->originZ));
                    bool hit = shapes.empty()
                        ? box.intersects(x, y, z, x + 1.0, y + 1.0, z + 1.0)
                        : false;
                    for (const auto& s : shapes) {
                        if (box.intersects(x + s[0], y + s[1], z + s[2],
                                           x + s[3], y + s[4], z + s[5])) {
                            hit = true;
                            break;
                        }
                    }
                    if (!hit) continue;
                    firstSolidX = std::min(firstSolidX, x);
                    lastSolidX = std::max(lastSolidX, x);
                    firstSolidZ = std::min(firstSolidZ, z);
                    lastSolidZ = std::max(lastSolidZ, z);
                    highestSolidY = std::max(highestSolidY, y);
                }
            }
        }

        const Math::Vec3d escapes[] = {
            {firstSolidX - box.x2 - COLLISION_EPSILON, 0.0, 0.0},
            {lastSolidX + 1.0 - box.x1 + COLLISION_EPSILON, 0.0, 0.0},
            {0.0, 0.0, firstSolidZ - box.z2 - COLLISION_EPSILON},
            {0.0, 0.0, lastSolidZ + 1.0 - box.z1 + COLLISION_EPSILON},
            {0.0, highestSolidY + 1.0 - box.y1 + COLLISION_EPSILON, 0.0}
        };
        double shortestEscape = std::numeric_limits<double>::infinity();
        for (const auto& escape : escapes) {
            const double distance = std::abs(escape.x) + std::abs(escape.y) + std::abs(escape.z);
            if (distance >= shortestEscape || collides(box.offset(escape.x, escape.y, escape.z))) continue;
            shortestEscape = distance;
            offsetX = escape.x;
            offsetY = escape.y;
            offsetZ = escape.z;
        }
    }
    const double pushOutX = offsetX;
    const double pushOutY = offsetY;
    const double pushOutZ = offsetZ;
    const auto boxAtOffset = [&]() {
        return box.offset(offsetX, offsetY, offsetZ);
    };
    const bool resolveZFirst = std::abs(movement.x) < std::abs(movement.z);
    const int axes[] = {1, resolveZFirst ? 2 : 0, resolveZFirst ? 0 : 2};
    const double requested[] = {movement.x, movement.y, movement.z};
    double applied[3] = {0.0, 0.0, 0.0};

    for (int axis : axes) {
        const double amount = requested[axis];
        if (std::abs(amount) <= COLLISION_EPSILON) continue;
        const double direction = amount > 0.0 ? 1.0 : -1.0;
        double remaining = amount;
        while (std::abs(remaining) > COLLISION_EPSILON) {
            const double step = direction * std::min(std::abs(remaining), MAX_COLLISION_STEP);
            double* axisOffset = axis == 0 ? &offsetX : axis == 1 ? &offsetY : &offsetZ;
            const double previousOffset = *axisOffset;
            *axisOffset = previousOffset + step;
            const Math::Box candidate = boxAtOffset();
            if (!collides(candidate)) {
                applied[axis] += step;
                remaining -= step;
                continue;
            }
            *axisOffset = previousOffset;

            double allowed = 0.0;
            double blocked = 1.0;
            for (int iteration = 0; iteration < 24; ++iteration) {
                const double fraction = (allowed + blocked) * 0.5;
                *axisOffset = previousOffset + step * fraction;
                if (collides(boxAtOffset())) blocked = fraction;
                else allowed = fraction;
            }
            const double clippedDistance = std::max(0.0, std::abs(step * allowed) - COLLISION_SEPARATION);
            const double clipped = direction * clippedDistance;
            *axisOffset = previousOffset + clipped;
            applied[axis] += clipped;
            if (axis == 1) result.verticalCollision = true;
            else result.horizontalCollision = true;
            break;
        }
    }

    result.movement = Math::Vec3d(pushOutX + applied[0], pushOutY + applied[1], pushOutZ + applied[2]);
    result.onGround = (result.verticalCollision && movement.y < 0.0) ||
                      collides(boxAtOffset().offset(0.0, -COLLISION_SEPARATION, 0.0));
    return result;
}

}