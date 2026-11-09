#include "entity/ItemEntity.h"

#include <algorithm>
#include <cmath>

namespace entity {

ItemEntity::ItemEntity(std::int32_t id, int itemId, int count, double x, double y, double z)
    : Entity(id), itemId_(itemId), count_(count) {
    setPosition(x, y, z);
}

void ItemEntity::tickWithCollision(const std::function<bool(const Math::Box&)>& collides) {
    // Java ItemEntity.tick -> travel: gravity 0.04, drag 0.98, terminal -0.5.
    constexpr double half = 0.125; // item bounding box half-extent
    velocityY_ -= 0.04;
    velocityY_ = std::max(velocityY_, -0.5);
    velocityX_ *= 0.98;
    velocityZ_ *= 0.98;

    auto collidesAt = [&](double nx, double ny, double nz) {
        return collides(Math::Box(nx - half, ny - half, nz - half,
                                  nx + half, ny + half, nz + half));
    };

    // Y axis first so items land on the ground.
    const double newY = y_ + velocityY_;
    if (!collidesAt(x_, newY, z_)) {
        y_ = newY;
        onGround_ = false;
    } else {
        velocityY_ = 0.0;
        onGround_ = true;
    }
    const double newX = x_ + velocityX_;
    if (!collidesAt(newX, y_, z_)) {
        x_ = newX;
    } else {
        velocityX_ = 0.0;
    }
    const double newZ = z_ + velocityZ_;
    if (!collidesAt(x_, y_, newZ)) {
        z_ = newZ;
    } else {
        velocityZ_ = 0.0;
    }
}

} // namespace entity
