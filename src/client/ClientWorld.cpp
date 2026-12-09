#include "client/ClientWorld.h"

#include "block/Blocks.h"
#include "world/gen/BiomeRegistry.h"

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

std::vector<ClientWorld::MoveCollider> ClientWorld::collectColliders(
    const Math::Box& box, const Math::Vec3d& movement) const {
    std::vector<MoveCollider> cells;
    // Every offset test inside moveResolved stays within `movement` of the
    // original box on each axis, so the union of all tested boxes is the box
    // swept through `movement`. Collect each overlapped block's collision
    // shapes once here; the per-iteration tests then only do box math.
    const double rx1 = box.x1 + std::min(0.0, movement.x);
    const double ry1 = box.y1 + std::min(0.0, movement.y);
    const double rz1 = box.z1 + std::min(0.0, movement.z);
    const double rx2 = box.x2 + std::max(0.0, movement.x);
    const double ry2 = box.y2 + std::max(0.0, movement.y);
    const double rz2 = box.z2 + std::max(0.0, movement.z);
    const int cx0 = static_cast<int>(std::floor(rx1));
    const int cy0 = static_cast<int>(std::floor(ry1));
    const int cz0 = static_cast<int>(std::floor(rz1));
    const int cx1 = static_cast<int>(std::floor(rx2));
    const int cy1 = static_cast<int>(std::floor(ry2));
    const int cz1 = static_cast<int>(std::floor(rz2));
    cells.reserve(static_cast<std::size_t>(cx1 - cx0 + 1) *
                  static_cast<std::size_t>(cy1 - cy0 + 1) *
                  static_cast<std::size_t>(cz1 - cz0 + 1));

    const bool snapshotValid = snapshot_ && snapshot_->isValid();
    for (int y = cy0; y <= cy1; ++y) {
        for (int z = cz0; z <= cz1; ++z) {
            for (int x = cx0; x <= cx1; ++x) {
                // Same solid/fallback rules as isSolidBlock(): out-of-bounds,
                // invalid or unloaded-chunk cells are solid only at y == 63.
                bool fallback = false;
                if (!snapshotValid ||
                    y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) {
                    fallback = true;
                } else {
                    const int localX = x - snapshot_->originX;
                    const int localZ = z - snapshot_->originZ;
                    if (localX < 0 || localX >= snapshot_->width ||
                        localZ < 0 || localZ >= snapshot_->depth) {
                        fallback = true;
                    } else if (!snapshot_->loadedChunks.empty()) {
                        const std::size_t columns =
                            static_cast<std::size_t>(snapshot_->width / 16);
                        const std::size_t chunkIndex =
                            static_cast<std::size_t>(localZ / 16) * columns +
                            static_cast<std::size_t>(localX / 16);
                        if (chunkIndex >= snapshot_->loadedChunks.size() ||
                            !snapshot_->loadedChunks[chunkIndex]) {
                            fallback = true;
                        }
                    }
                }
                // getBlock bounds-checks, so out-of-range local coords and a
                // null snapshot both yield air (empty shapes -> full cell for
                // the y == 63 fallback, exactly like the old collides()).
                const std::uint16_t rawId = snapshot_
                    ? snapshot_->getBlock(x - snapshot_->originX, y,
                                         z - snapshot_->originZ)
                    : 0;
                const auto* shapes = &block::Blocks::collisionShapes(rawId);
                if (fallback ? (y != 63) : shapes->empty()) continue;
                cells.push_back({static_cast<double>(x), static_cast<double>(y),
                                 static_cast<double>(z), shapes});
            }
        }
    }
    return cells;
}

bool ClientWorld::collidesCells(const std::vector<MoveCollider>& cells,
                                const Math::Box& box) {
    for (const MoveCollider& cell : cells) {
        if (cell.shapes->empty()) {
            if (box.intersects(cell.x0, cell.y0, cell.z0,
                               cell.x0 + 1.0, cell.y0 + 1.0, cell.z0 + 1.0))
                return true;
            continue;
        }
        for (const auto& s : *cell.shapes) {
            if (box.intersects(cell.x0 + s[0], cell.y0 + s[1], cell.z0 + s[2],
                               cell.x0 + s[3], cell.y0 + s[4], cell.z0 + s[5]))
                return true;
        }
    }
    return false;
}

bool ClientWorld::collides(const Math::Box& box) const {
    return collidesCells(collectColliders(box, Math::Vec3d()), box);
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

std::string ClientWorld::blockNameAt(double x, double y, double z) const {
    if (!snapshot_ || !snapshot_->isValid()) return "unloaded";
    const int bx = static_cast<int>(std::floor(x));
    const int by = static_cast<int>(std::floor(y));
    const int bz = static_cast<int>(std::floor(z));
    const int localX = bx - snapshot_->originX;
    const int localZ = bz - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 ||
        localZ >= snapshot_->depth || by < snapshot_->minY ||
        by >= snapshot_->minY + snapshot_->height) {
        return "out-of-bounds";
    }
    if (!snapshot_->loadedChunks.empty()) {
        const std::size_t columns =
            static_cast<std::size_t>(snapshot_->width / 16);
        const std::size_t chunkIndex =
            static_cast<std::size_t>(localZ / 16) * columns + localX / 16;
        if (chunkIndex >= snapshot_->loadedChunks.size() ||
            !snapshot_->loadedChunks[chunkIndex]) {
            return "chunk-unloaded";
        }
    }
    return block::Blocks::fromRawId(
               snapshot_->getBlock(localX, by, localZ)).name;
}

bool ClientWorld::isGroundBlockLoaded(const Math::Box& box) const {
    if (!snapshot_ || !snapshot_->isValid()) return false;
    const int blockX = static_cast<int>(std::floor((box.x1 + box.x2) * 0.5));
    const int blockY = static_cast<int>(std::floor(box.y1 - 1.0));
    const int blockZ = static_cast<int>(std::floor((box.z1 + box.z2) * 0.5));
    const int localX = blockX - snapshot_->originX;
    const int localZ = blockZ - snapshot_->originZ;
    // Java World.isBlockLoaded is a per-COLUMN check: it does not care that
    // y is below minY or above the build height — a loaded chunk column
    // counts as loaded at any Y. Gating on blockY here made falls below
    // y=0 take the unloaded fallback (vy forced to 0) and hover in the void.
    (void)blockY;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth)
        return false;
    if (!snapshot_->loadedChunks.empty()) {
        const std::size_t columns = static_cast<std::size_t>(snapshot_->width / 16);
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * columns + localX / 16;
        if (chunkIndex >= snapshot_->loadedChunks.size() || !snapshot_->loadedChunks[chunkIndex])
            return false;
    }
    return true;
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

ClientWorld::MoveResult ClientWorld::move(const Math::Box& box,
                                          const Math::Vec3d& movement,
                                          double stepHeight,
                                          bool onGroundBefore) const {
    // Line-for-line port of Java Entity.move's step assist
    // (minecraftsource Entity.java ~line 660): when a horizontal axis was
    // blocked and (onGround || (verticalCollision && movement.y < 0)),
    // try TWO candidates and keep the one with more horizontal progress:
    //   A) {mx, stepHeight, mz} — rise while moving forward
    //   B) {0, stepHeight, 0} against the horizontally-stretched box, then
    //      {mx, 0, mz} against the risen box — rise first, then walk
    // The winner drops back down by (-bestY + movement.y) so it lands on
    // the step instead of floating.
    const auto horizLenSq = [](const Math::Vec3d& v) {
        return v.x * v.x + v.z * v.z;
    };
    const auto approxEq = [](double a, double b) {
        return std::abs(a - b) < 1.0e-5; // MathHelper.method_20390
    };

    MoveResult result = moveResolved(box, movement);
    const bool xBlocked = !approxEq(movement.x, result.movement.x);
    const bool zBlocked = !approxEq(movement.z, result.movement.z);
    const bool canStep = stepHeight > 0.0 && (xBlocked || zBlocked) &&
        (onGroundBefore || (result.verticalCollision && movement.y < 0.0));
    if (!canStep) {
        result.horizontalCollision = xBlocked || zBlocked;
        result.verticalCollision = !approxEq(movement.y, result.movement.y);
        result.onGround = result.verticalCollision && movement.y < 0.0;
        return result;
    }

    // Candidate A: rise while moving (Java vec3d2).
    Math::Vec3d best =
        moveResolved(box, {movement.x, stepHeight, movement.z}).movement;
    // Candidate B: pure rise against the swept box, then horizontal from
    // the risen position (Java vec3d3/vec3d4).
    const Math::Box stretched = box.stretch(movement.x, 0.0, movement.z);
    const Math::Vec3d rise =
        moveResolved(stretched, {0.0, stepHeight, 0.0}).movement;
    if (rise.y < stepHeight) {
        const Math::Box risenBox = box.offset(rise);
        const Math::Vec3d horiz =
            moveResolved(risenBox, {movement.x, 0.0, movement.z}).movement;
        const Math::Vec3d candidate{horiz.x, horiz.y + rise.y, horiz.z + rise.z};
        if (horizLenSq(candidate) > horizLenSq(best)) best = candidate;
    }
    if (horizLenSq(best) <= horizLenSq(result.movement)) {
        result.horizontalCollision = xBlocked || zBlocked;
        result.verticalCollision = !approxEq(movement.y, result.movement.y);
        result.onGround = result.verticalCollision && movement.y < 0.0;
        return result;
    }
    // Winner: drop from the stepped position by (-bestY + movement.y).
    const Math::Box bestBox = box.offset(best);
    const Math::Vec3d drop =
        moveResolved(bestBox, {0.0, -best.y + movement.y, 0.0}).movement;
    result.movement = Math::Vec3d(best.x + drop.x, best.y + drop.y, best.z + drop.z);
    // Flags are computed from the FINAL displacement vs the input movement,
    // exactly like Java Entity.move's tail.
    result.horizontalCollision =
        !approxEq(movement.x, result.movement.x) ||
        !approxEq(movement.z, result.movement.z);
    result.verticalCollision = !approxEq(movement.y, result.movement.y);
    result.onGround = result.verticalCollision && movement.y < 0.0;
    return result;
}

ClientWorld::MoveResult ClientWorld::moveResolved(const Math::Box& box, const Math::Vec3d& movement) const {
    MoveResult result;
    // Java Entity.method_20737: resolve Y first, then the LARGER horizontal
    // axis, then the smaller one clipped against the box already offset by
    // the previous axes. Each axis gets the maximum offset that doesn't
    // intersect any collision shape (VoxelShapes.calculateMaxOffset).
    // Colliders are collected once for the whole swept region — the binary
    // search then only re-tests box-vs-shape math, not the block registry.
    const auto cells = collectColliders(box, movement);
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetZ = 0.0;

    // Exact continuous collision per axis — the VoxelShapes.
    // calculateMaxOffset equivalent. The old endpoint-test + binary search
    // tunneled: with terminal fall speed (~-3.9/tick) the box could jump
    // clean past a thin floor into air below, see no collision at the
    // endpoint, and apply the full move — falling THROUGH the world. For
    // every collider AABB we compute the entry distance along the movement
    // axis and keep the minimum, so the first blocking face always wins.
    const auto maxOffset = [&](int axis, double amount) -> double {
        if (amount == 0.0) return 0.0;
        const double direction = amount > 0.0 ? 1.0 : -1.0;
        const double extent = std::abs(amount);
        const Math::Box base = box.offset(offsetX, offsetY, offsetZ);
        const double bLo[3] = {base.x1, base.y1, base.z1};
        const double bHi[3] = {base.x2, base.y2, base.z2};
        static const std::array<float, 6> kFullCell{{0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}};
        double allowed = extent;
        for (const MoveCollider& cell : cells) {
            const std::size_t shapeCount =
                cell.shapes->empty() ? 1 : cell.shapes->size();
            for (std::size_t si = 0; si < shapeCount; ++si) {
                const auto& s = cell.shapes->empty()
                    ? kFullCell : (*cell.shapes)[si];
                const double sLo[3] = {cell.x0 + s[0], cell.y0 + s[1], cell.z0 + s[2]};
                const double sHi[3] = {cell.x0 + s[3], cell.y0 + s[4], cell.z0 + s[5]};
                // Perpendicular axes must strictly overlap (touching faces
                // don't collide, matching Box::intersects).
                bool perpendicular = true;
                for (int p = 0; p < 3; ++p) {
                    if (p == axis) continue;
                    if (!(bLo[p] < sHi[p] && bHi[p] > sLo[p])) {
                        perpendicular = false;
                        break;
                    }
                }
                if (!perpendicular) continue;
                // Interval overlap on the movement axis: the box sweeps
                // [bLo + t*dir, bHi + t*dir]; it intersects the shape while
                // t is in [tEnter, tExit].
                const double tEnter = direction > 0.0
                    ? sLo[axis] - bHi[axis]
                    : bLo[axis] - sHi[axis];
                const double tExit = direction > 0.0
                    ? sHi[axis] - bLo[axis]
                    : bHi[axis] - sLo[axis];
                if (tExit <= 0.0) continue;  // shape already behind us
                // Outside the shape: stop at first contact (tEnter).
                // Already overlapping it (tEnter < 0): vanilla's
                // calculateMaxDistance returns the distance to the EXIT
                // face so entities can push out of blocks instead of
                // freezing inside them — tExit is that escape distance.
                const double tHit = tEnter >= 0.0 ? tEnter : tExit;
                if (tHit < allowed) {
                    allowed = tHit;
                    if (allowed <= 0.0) return 0.0;
                }
            }
        }
        return direction * allowed;
    };

    const double appliedY = maxOffset(1, movement.y);
    offsetY += appliedY;

    double appliedX;
    double appliedZ;
    if (std::abs(movement.x) >= std::abs(movement.z)) {
        // Java: |dx| >= |dz| → X resolves first, Z clips against box+X.
        appliedX = maxOffset(0, movement.x);
        offsetX += appliedX;
        appliedZ = maxOffset(2, movement.z);
        offsetZ += appliedZ;
    } else {
        // |dx| < |dz| → Z resolves first, X clips against box+Z.
        appliedZ = maxOffset(2, movement.z);
        offsetZ += appliedZ;
        appliedX = maxOffset(0, movement.x);
        offsetX += appliedX;
    }

    result.movement = Math::Vec3d(appliedX, appliedY, appliedZ);
    result.horizontalCollision = movement.x != appliedX || movement.z != appliedZ;
    result.verticalCollision = movement.y != appliedY;
    // Java Entity.move: onGround = verticalCollision && movement.y < 0.
    result.onGround = result.verticalCollision && movement.y < 0.0;
    return result;
}

std::uint16_t ClientWorld::getBlockId(int x, int y, int z) const {
    if (!snapshot_) return 0;
    const int localX = x - snapshot_->originX;
    const int localZ = z - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 ||
        localZ >= snapshot_->depth || y < snapshot_->minY ||
        y >= snapshot_->minY + snapshot_->height) {
        return 0;
    }
    return snapshot_->getBlock(localX, y, localZ);
}

bool ClientWorld::containsPosition(double x, double z) const {
    if (!snapshot_) return true;   // no snapshot: don't gate the sim
    return x >= snapshot_->originX &&
           x < snapshot_->originX + snapshot_->width &&
           z >= snapshot_->originZ &&
           z < snapshot_->originZ + snapshot_->depth;
}

bool ClientWorld::isChunkColumnLoaded(double x, double z) const {
    if (!snapshot_ || snapshot_->loadedChunks.empty()) return false;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;
    const int chunkX = static_cast<int>(std::floor(x / 16.0)) -
                       snapshot_->originX / 16;
    const int chunkZ = static_cast<int>(std::floor(z / 16.0)) -
                       snapshot_->originZ / 16;
    if (chunkX < 0 || chunkX >= columns || chunkZ < 0 || chunkZ >= rows)
        return false;
    return snapshot_->loadedChunks[
        static_cast<std::size_t>(chunkZ) * columns + chunkX] != 0;
}

std::string ClientWorld::biomeNameAt(double x, double z) const {
    if (!snapshot_ || snapshot_->width <= 0 || snapshot_->depth <= 0 ||
        snapshot_->biomes.empty()) {
        return "?";
    }
    const int lx = static_cast<int>(std::floor(x)) - snapshot_->originX;
    const int lz = static_cast<int>(std::floor(z)) - snapshot_->originZ;
    if (lx < 0 || lx >= snapshot_->width || lz < 0 || lz >= snapshot_->depth)
        return "?";
    return world::gen::BiomeRegistry::fromRawId(
        snapshot_->biomes[static_cast<std::size_t>(lz) * snapshot_->width + lx])
        .name;
}

bool ClientWorld::isRaycastBlocking(int x, int y, int z) const {
    const std::uint16_t id = getBlockId(x, y, z);
    if (id == 0) return false;
    const auto& def = block::Blocks::fromRawId(id);
    return def.solid && !def.fluid;
}

}