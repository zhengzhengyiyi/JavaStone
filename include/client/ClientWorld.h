#pragma once

#include "network/Packets.h"
#include "util/math/Box.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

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
    // Java World.isBlockLoaded at (centerX, box.y1 - 1, centerZ) — used for
    // the travel gravity fallback when the ground block isn't streamed in.
    bool isGroundBlockLoaded(const Math::Box& box) const;
    // Debug helper: block name at a world position ("minecraft:air" when
    // out of bounds/unloaded) — used by the rubber-band diagnostic log.
    std::string blockNameAt(double x, double y, double z) const;
    Math::Vec3d adjustMovementForSneaking(const Math::Box& box,
                                         const Math::Vec3d& movement,
                                         double stepHeight = 0.6) const;
    struct MoveResult {
        Math::Vec3d movement;
        bool horizontalCollision = false;
        bool verticalCollision = false;
        bool onGround = false;
    };
    // stepHeight > 0 enables Java's step assist (Entity.stepHeight = 0.6 for
    // players): when horizontal movement is blocked and (onGroundBefore ||
    // (verticalCollision && movement.y < 0)) — Java's exact condition —
    // retry carrying the motion upward by stepHeight and drop back down,
    // accepting it when it makes more horizontal progress. Pass 0 to disable.
    MoveResult move(const Math::Box& box, const Math::Vec3d& movement,
                    double stepHeight, bool onGroundBefore) const;

private:
    MoveResult moveResolved(const Math::Box& box, const Math::Vec3d& movement) const;
    // One overlapped block cell's collision data, gathered once per move so
    // the binary-search offset tests don't re-query the block registry for
    // every iteration (the old path did ~10k registry lookups per tick).
    struct MoveCollider {
        double x0, y0, z0;  // cell min corner in world coords
        const std::vector<std::array<float, 6>>* shapes; // empty -> whole cell
    };
    std::vector<MoveCollider> collectColliders(const Math::Box& box,
                                             const Math::Vec3d& movement) const;
    static bool collidesCells(const std::vector<MoveCollider>& cells,
                              const Math::Box& box);
    bool isSolidBlock(int x, int y, int z) const;
    bool isWaterBlock(int x, int y, int z) const;
    bool collides(const Math::Box& box) const;

    std::shared_ptr<const ::network::WorldSnapshot> snapshot_;
};

}
