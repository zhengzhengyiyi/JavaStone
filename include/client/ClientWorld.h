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
    // Raw block id at world coords (0 = air/outside the snapshot). Unlike
    // isSolidBlock this reports the real streamed data with no y==63
    // fallback — for gameplay queries (mob AI goals, block scans).
    std::uint16_t getBlockId(int x, int y, int z) const;
    // True when (x,z) lies inside the snapshot's XZ bounds — the "is the
    // player's column streamed in" gate used by movement sim.
    bool containsPosition(double x, double z) const;
    // Chunk-column loaded check for entity render gating (Java's
    // isPositionLoaded on the render path). False without a snapshot.
    bool isChunkColumnLoaded(double x, double z) const;
    // Biome name at a column for the F3 overlay ("minecraft:plains",
    // "?" when the snapshot has no biome data).
    std::string biomeNameAt(double x, double z) const;
    // Sight-line blocker: solid, non-fluid block at world coords.
    // Unloaded/out-of-bounds cells return false (they don't block).
    bool isRaycastBlocking(int x, int y, int z) const;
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
