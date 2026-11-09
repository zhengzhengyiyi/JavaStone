#pragma once

#include "network/Packets.h"
#include "util/math/Box.h"

#include <memory>

namespace client {

class ClientWorld {
public:
    explicit ClientWorld(std::shared_ptr<const ::network::WorldSnapshot> snapshot);
    void setSnapshot(std::shared_ptr<const ::network::WorldSnapshot> snapshot);

    bool doesNotCollide(const Math::Box& box) const;
    bool hasSupport(const Math::Box& box, double probeDistance = 0.05) const;
    bool isTouchingWater(const Math::Box& box) const;
    bool isWaterAt(double x, double y, double z) const;
    double getGroundSlipperiness(const Math::Box& box) const;
    Math::Vec3d adjustMovementForSneaking(const Math::Box& box,
                                         const Math::Vec3d& movement,
                                         double stepHeight = 0.6) const;
    struct MoveResult {
        Math::Vec3d movement;
        bool horizontalCollision = false;
        bool verticalCollision = false;
        bool onGround = false;
    };
    MoveResult move(const Math::Box& box, const Math::Vec3d& movement) const;

private:
    bool isSolidBlock(int x, int y, int z) const;
    bool isWaterBlock(int x, int y, int z) const;
    bool collides(const Math::Box& box) const;

    std::shared_ptr<const ::network::WorldSnapshot> snapshot_;
};

}
