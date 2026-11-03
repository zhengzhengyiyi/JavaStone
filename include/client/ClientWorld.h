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
    struct MoveResult {
        Math::Vec3d movement;
        bool horizontalCollision = false;
        bool verticalCollision = false;
        bool onGround = false;
    };
    MoveResult move(const Math::Box& box, const Math::Vec3d& movement) const;

private:
    bool isSolidBlock(int x, int y, int z) const;
    bool collides(const Math::Box& box) const;

    std::shared_ptr<const ::network::WorldSnapshot> snapshot_;
};

}
