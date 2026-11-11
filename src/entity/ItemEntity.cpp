#include "entity/ItemEntity.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace entity {

ItemEntity::ItemEntity(std::int32_t id, int itemId, int count, double x, double y, double z)
    : Entity(id), itemId_(itemId), count_(count) {
    setPosition(x, y, z);
}

void ItemEntity::tickWithCollision(
        const std::function<bool(const Math::Box&)>& collides,
        const std::function<float(const Math::Box&)>& getSlipperiness) {
    // Java ItemEntity.tick: pickup delay counts down inside the entity tick.
    if (pickupDelay_ > 0 && pickupDelay_ != std::numeric_limits<int>::max()) {
        --pickupDelay_;
    }
    // Gravity -0.04 every tick (Java skips this only in water, which we
    // don't simulate for items yet). Terminal clamp kept so the
    // non-swept collision below can't tunnel through thin floors.
    velocityY_ -= 0.04;
    velocityY_ = std::max(velocityY_, -0.5);

    // Java only integrates motion when airborne, moving fast enough, or on
    // a 4-tick cadence — settled items skip the move+drag entirely.
    const double horizSpeedSq = velocityX_ * velocityX_ + velocityZ_ * velocityZ_;
    const bool shouldMove = !onGround_ || horizSpeedSq > 1.0e-10 ||
        ((age_ + id_) % 4 == 0);
    if (!shouldMove) return;

    constexpr double half = 0.125; // item bounding box half-extent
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

    // Java travel drag: ground friction is the block's slipperiness * 0.98,
    // air drag is 0.98; on ground Y velocity is flipped * -0.5 (bounce).
    float slipperiness = 0.6f;
    if (getSlipperiness) {
        slipperiness = getSlipperiness(Math::Box(x_ - half, y_ - half, z_ - half,
                                                  x_ + half, y_ + half, z_ + half));
    }
    const float f = onGround_ ? slipperiness * 0.98f : 0.98f;
    velocityX_ *= f;
    velocityZ_ *= f;
    velocityY_ *= 0.98;
    if (onGround_) velocityY_ *= -0.5;
}

} // namespace entity

namespace entity {

// Java EyeOfEnderEntity: the eye homes toward a point ~12 blocks along the
// direction of the stronghold (raised 8) and lives 80 ticks; on expiry it
// drops as an item 4 times out of 5 and shatters the rest.
void ItemEntity::signalToEnderEye(double tx, double ty, double tz) {
    const double dx = tx - x_;
    const double dz = tz - z_;
    const double hdist = std::sqrt(dx * dx + dz * dz);
    double ex = tx, ey = ty, ez = tz;
    if (hdist > 12.0) {
        ex = x_ + dx / hdist * 12.0;
        ey = y_ + 8.0;
        ez = z_ + dz / hdist * 12.0;
    }
    eyeTarget_ = {ex, ey, ez};
    eyeLife_ = 0;
    eyeDropsItem_ = (getId() % 5) != 0;
}

ItemEntity::EyeTickResult ItemEntity::tickEnderEye() {
    // Move with current velocity, then steer toward the target (no gravity,
    // no collision — the eye flies through blocks like Java's).
    x_ += velocityX_;
    y_ += velocityY_;
    z_ += velocityZ_;
    onGround_ = false;

    if (eyeTarget_) {
        const double tx = (*eyeTarget_)[0];
        const double ty = (*eyeTarget_)[1];
        const double tz = (*eyeTarget_)[2];
        const double dx = tx - x_;
        const double dz = tz - z_;
        const double g = std::sqrt(dx * dx + dz * dz);
        const double h = std::atan2(dz, dx);
        const double f = std::sqrt(velocityX_ * velocityX_ +
                                   velocityZ_ * velocityZ_);
        // Java: horizontal speed eases toward the remaining distance.
        double i = f + (g - f) * 0.0025;
        if (g < 1.0) i *= 0.8;
        const int k = y_ < ty ? 1 : -1;
        velocityX_ = std::cos(h) * i;
        velocityZ_ = std::sin(h) * i;
        velocityY_ += (k - velocityY_) * 0.015;
        if (g < 1.0) { velocityX_ *= 0.8; velocityZ_ *= 0.8; velocityY_ *= 0.8; }
    }

    if (++eyeLife_ > 80) {
        return eyeDropsItem_ ? EyeTickResult::DropItem : EyeTickResult::Shatter;
    }
    return EyeTickResult::Flying;
}

void ItemEntity::convertEyeToItem() {
    eyeTarget_.reset();
    eyeLife_ = 0;
    velocityX_ = velocityY_ = velocityZ_ = 0.0;
    pickupDelay_ = 10;
}

} // namespace entity
