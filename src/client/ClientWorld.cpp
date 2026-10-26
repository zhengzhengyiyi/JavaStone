#include "client/ClientWorld.h"

#include "block/Blocks.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace client {
namespace {

constexpr double COLLISION_EPSILON = 1.0e-7;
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

    return block::Blocks::fromRawId(snapshot_->getBlock(localX, y, localZ)).solid;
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
                if (box.intersects(x, y, z, x + 1.0, y + 1.0, z + 1.0)) return true;
            }
        }
    }
    return false;
}

bool ClientWorld::doesNotCollide(const Math::Box& box) const {
    return !collides(box);
}

ClientWorld::MoveResult ClientWorld::move(const Math::Box& box, const Math::Vec3d& movement) const {
    MoveResult result;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetZ = 0.0;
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
            for (int iteration = 0; iteration < 16; ++iteration) {
                const double fraction = (allowed + blocked) * 0.5;
                *axisOffset = previousOffset + step * fraction;
                if (collides(boxAtOffset())) blocked = fraction;
                else allowed = fraction;
            }
            const double clipped = step * allowed;
            *axisOffset = previousOffset + clipped;
            applied[axis] += clipped;
            if (axis == 1) result.verticalCollision = true;
            else result.horizontalCollision = true;
            break;
        }
    }

    result.movement = Math::Vec3d(applied[0], applied[1], applied[2]);
    result.onGround = result.verticalCollision && movement.y < 0.0;
    return result;
}

}