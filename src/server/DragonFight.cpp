#include "server/DragonFight.h"

#include "block/Blocks.h"
#include "util/Logger.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace server {

namespace {

constexpr double kPi = 3.14159265358979323846;

inline double dist2(double ax, double ay, double az,
                    double bx, double by, double bz) {
    const double dx = ax - bx, dy = ay - by, dz = az - bz;
    return dx * dx + dy * dy + dz * dz;
}

inline double wrapDegrees(double deg) {
    deg = std::fmod(deg + 180.0, 360.0);
    if (deg < 0.0) deg += 360.0;
    return deg - 180.0;
}

// Java EnderDragonEntity.horizontalCollision/verticalCollision: set by
// move() when the entity bounding box overlaps a movement-blocking
// block. Our dragon integrates position without collision resolution,
// so DyingPhase approximates it by testing the body volume for solid
// blocks through the End world hook.
bool dragonCollides(const entity::PassiveAnimalEntity& dragon,
                    const DragonFightHooks& hooks) {
    // Non-generating lookup only — a collision scan must never trigger
    // chunk worldgen (unloaded reads as air, matching Java's loaded-only
    // collision).
    const auto getBlock = hooks.getBlockLoaded ? hooks.getBlockLoaded
                                               : hooks.getBlock;
    if (!getBlock) return false;
    const Math::Box box = dragon.getBoundingBox();
    const double hw = box.x2 - dragon.getX();
    // Java's dragon PARTS (wings ~4.5 out, head/neck/tail further) carry
    // their own hitboxes well beyond the body box, so the effective
    // collision volume is much larger — expand the body half-width by a
    // part margin. Sample every block across the underside band where a
    // dive clips the fountain column/rim.
    const double margin = 4.0;   // wing/neck parts reach ~4-5 past torso
    const double x0 = dragon.getX() - hw - margin, x1 = dragon.getX() + hw + margin;
    // Java's move() sweeps the whole body (8 tall) plus head/neck/tail
    // parts above and below — scan the full body height with a part
    // margin, not just the underside band.
    const double y0 = box.y1 - 2.0, y1 = box.y2 + 2.0;
    const double z0 = dragon.getZ() - hw - margin, z1 = dragon.getZ() + hw + margin;
    for (int bx = static_cast<int>(std::floor(x0));
         bx <= static_cast<int>(std::floor(x1)); bx += 2) {
        for (int by = static_cast<int>(std::floor(y0));
             by <= static_cast<int>(std::floor(y1)); ++by) {
            for (int bz = static_cast<int>(std::floor(z0));
                 bz <= static_cast<int>(std::floor(z1)); bz += 2) {
                const std::uint16_t id = getBlock(bx, by, bz);
                if (id == 0) continue;
                const auto& def = ::block::Blocks::fromRawId(id);
                if (def.solid && !def.fluid) return true;
            }
        }
    }
    return false;
}

// Java Phase.getMaxYAcceleration (method_6846): caps how fast the dragon
// may close vertical distance per tick — the climb/dive rate that makes
// charge approaches and landing swoops behave like vanilla.
double maxYAcceleration(DragonPhase phase) {
    switch (phase) {
        case DragonPhase::kChargingPlayer:
        case DragonPhase::kDying:          return 3.0;
        case DragonPhase::kHover:          return 1.0;
        case DragonPhase::kLanding:        return 1.5;
        default:                           return 0.6;
    }
}

// Java Phase.method_6847 — yaw steering factor from horizontal speed.
// The dragon turns sharply when slow and sluggishly when fast; Landing
// overrides with g/f (almost no turn authority while touching down).
double yawSteerFactor(DragonPhase phase, double horizSpeed) {
    const double f = horizSpeed + 1.0;
    const double g = std::min(f, 40.0);
    if (phase == DragonPhase::kLanding) return g / f;
    return 0.7 / (g * f);
}

} // namespace

EnderDragonBrain::EnderDragonBrain(std::int64_t worldSeed)
    : worldSeed_(worldSeed), rng_(static_cast<std::uint32_t>(worldSeed ^ 0x9E3779B9u)) {}

// ---------------------------------------------------------------------
// Waypoint graph (Java method_6818 / method_6822 / method_6833)
// ---------------------------------------------------------------------

void EnderDragonBrain::buildNodes(const DragonFightHooks& hooks) {
    if (nodesBuilt_) return;
    nodesBuilt_ = true;
    // Three rings around the exit portal: radius 60 (12 nodes, 30 deg),
    // 40 (8 nodes, 22.5 deg), 20 (4 nodes, 45 deg). Java's per-node `j`
    // is 5 for the outer ring, 5+10=15 for the middle ring and stays 5
    // for the inner ring (the `j += 10` only runs in the middle branch).
    struct NodeRing { double angleStep; int count; double radius; int yOff; };
    static const NodeRing rings[3] = {
        {0.2617994, 12, 60.0, 5},
        {0.3926991, 8, 40.0, 15},
        {0.7853982, 4, 20.0, 5},
    };
    int i = 0;
    for (const auto& ring : rings) {
        for (int k = 0; k < ring.count; ++k, ++i) {
            const double angle = 2.0 * (-kPi + ring.angleStep * k);
            const double nx = std::floor(ring.radius * std::cos(angle));
            const double nz = std::floor(ring.radius * std::sin(angle));
            int topY = 0;
            if (hooks.nodeSurfaceY) {
                topY = hooks.nodeSurfaceY(static_cast<int>(nx),
                                          static_cast<int>(nz));
            }
            // Java: max(world.getSeaLevel()+10, topY + j); the End's
            // sea level is 63 -> floor of 73.
            const int y = std::max(73, topY + ring.yOff);
            nodes_[i] = {nx, static_cast<double>(y), nz};
        }
    }
}

int EnderDragonBrain::nodeIndexAt(double x, double y, double z,
                                 const DragonFightHooks& hooks) {
    // Java method_6822: nearest node by squared distance; when no
    // crystals are alive the scan starts at node 12 (inner rings only).
    buildNodes(hooks);
    // Java: j = 12 when fight == null OR aliveEndCrystals == 0 — with
    // no fight (hook unset) only the inner rings are searchable.
    const bool innerOnly = !hooks.aliveEndCrystals ||
                           hooks.aliveEndCrystals() == 0;
    int lo = innerOnly ? 12 : 0;
    int best = lo;
    float bestDist = std::numeric_limits<float>::max();
    const PathNode target{std::floor(x), std::floor(y), std::floor(z)};
    for (int k = lo; k < 24; ++k) {
        const auto& n = nodes_[k];
        const double dx = n.x - target.x;
        const double dy = n.y - target.y;
        const double dz = n.z - target.z;
        const float d = static_cast<float>(dx * dx + dy * dy + dz * dz);
        if (d < bestDist) { bestDist = d; best = k; }
    }
    return best;
}

std::vector<EnderDragonBrain::PathNode> EnderDragonBrain::findPath(
    int from, int to, const DragonFightHooks& hooks,
    const std::optional<PathNode>& customEnd) {
    // Port of Java method_6833: A* over the 24-node bitmask graph with
    // the same "closest seen node" fallback (pathNode4). When no
    // crystals are alive only nodes 12..23 may be entered.
    buildNodes(hooks);
    if (from < 0 || from >= 24 || to < 0 || to >= 24) return {};
    const bool hasCustom = customEnd.has_value();
    const PathNode endNode = hasCustom ? *customEnd : nodes_[to];

    // Java distanceToNearestTarget = PathNode.getDistance — EUCLIDEAN
    // distance to the goal node (the g-score also sums Euclidean steps).
    auto distToEnd = [&](const PathNode& n) {
        const double dx = n.x - endNode.x;
        const double dy = n.y - endNode.y;
        const double dz = n.z - endNode.z;
        return static_cast<float>(
            std::sqrt(dx * dx + dy * dy + dz * dz));
    };

    const bool innerOnly = !hooks.aliveEndCrystals ||
                           hooks.aliveEndCrystals() == 0;
    const int lo = innerOnly ? 12 : 0;

    std::array<float, 24> g{};
    std::array<float, 24> h{};
    std::array<int, 24> parent{};
    std::array<bool, 24> closed{};
    std::array<bool, 24> open{};
    g.fill(std::numeric_limits<float>::max());
    parent.fill(-1);
    for (int i = 0; i < 24; ++i) h[i] = distToEnd(nodes_[i]);

    g[from] = 0.0f;
    open[from] = true;
    int bestNode = from;
    float bestH = h[from];
    int found = -1;

    for (;;) {
        int current = -1;
        float bestF = std::numeric_limits<float>::max();
        for (int i = 0; i < 24; ++i) {
            if (!open[i]) continue;
            const float f = g[i] + h[i];
            if (f < bestF) { bestF = f; current = i; }
        }
        if (current < 0) break;   // open set exhausted
        open[current] = false;
        if (h[current] < bestH) { bestH = h[current]; bestNode = current; }
        if (current == to) { found = current; break; }
        closed[current] = true;

        for (int n = lo; n < 24; ++n) {
            if ((kNodeLinks[current] & (1u << n)) == 0) continue;
            if (closed[n]) continue;
            const double dx = nodes_[current].x - nodes_[n].x;
            const double dy = nodes_[current].y - nodes_[n].y;
            const double dz = nodes_[current].z - nodes_[n].z;
            const float step = static_cast<float>(
                std::sqrt(dx * dx + dy * dy + dz * dz));
            const float ng = g[current] + step;
            if (open[n] && !(ng < g[n])) continue;
            parent[n] = current;
            g[n] = ng;
            open[n] = true;
        }
    }
    if (found < 0) {
        if (bestNode == from) return {};   // Java: pathNode4 == start -> null
        found = bestNode;
    }

    std::vector<int> indices;
    for (int n = found; n >= 0; n = parent[n]) indices.push_back(n);
    std::reverse(indices.begin(), indices.end());

    std::vector<PathNode> out;
    out.reserve(indices.size() + (hasCustom ? 1 : 0));
    for (const int idx : indices) out.push_back(nodes_[idx]);
    if (hasCustom) out.push_back(*customEnd);
    return out;
}

// ---------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------

void EnderDragonBrain::advancePathTarget(const DragonFightHooks& hooks) {
    // Java method_6842/6845/6859/6861: target = current path position,
    // then advance. y += random*20 (the `while (f < y)` loop never
    // iterates, so f is always nodeY + rand*20).
    if (pathPos_ >= path_.size()) return;
    const PathNode& n = path_[pathPos_++];
    target_ = Math::Vec3d(n.x, n.y + randUnit_(rng_) * 20.0, n.z);
    hasTarget_ = true;
    (void)hooks;
}

void EnderDragonBrain::repathOrbit(entity::PassiveAnimalEntity& dragon,
                                   bool& flipFlag, bool crystalsDeadRestrict,
                                   const DragonFightHooks& hooks) {
    // Shared node math from HoldingPatternPhase.method_6841 and
    // StrafePlayerPhase.method_6860: nearest node to the dragon is the
    // path start; the goal is a neighbouring ring node, biased by the
    // flip flag and the alive-crystal count.
    const int start = nodeIndexAt(dragon.getX(), dragon.getY(), dragon.getZ(),
                                  hooks);
    int goal = start;
    if (static_cast<int>(rng_() % 8) == 0) {
        flipFlag = !flipFlag;
        goal += 6;
    }
    goal = flipFlag ? goal + 1 : goal - 1;
    const int alive = hooks.aliveEndCrystals ? hooks.aliveEndCrystals() : 0;
    if (crystalsDeadRestrict ? (alive <= 0) : (alive < 0)) {
        // Java HoldingPattern uses `< 0` (dead branch — ported
        // verbatim); Strafe/Takeoff use `<= 0`.
        goal -= 12;
        goal &= 7;
        goal += 12;
    } else {
        goal %= 12;
        if (goal < 0) goal += 12;
    }
    path_ = findPath(start, goal, hooks, std::nullopt);
    pathPos_ = path_.empty() ? 0 : 1;   // Java path.next() skips the start
    advancePathTarget(hooks);
}

Math::Vec3d EnderDragonBrain::fountainTop(const DragonFightHooks& hooks) const {
    // Java getTopPosition(MOTION_BLOCKING_NO_LEAVES, EndPortalFeature.ORIGIN)
    // -> the bedrock column top of the exit fountain at (0,0).
    int topY = 0;
    if (hooks.topMotionY) topY = hooks.topMotionY(0, 0);
    return Math::Vec3d(0.0, static_cast<double>(topY), 0.0);
}

Math::Vec3d EnderDragonBrain::forwardVec(
    const entity::PassiveAnimalEntity& dragon) const {
    const double yaw = dragon.getYaw() * (kPi / 180.0);
    return Math::Vec3d(-std::sin(yaw), 0.0, std::cos(yaw));
}

Math::Vec3d EnderDragonBrain::headPos(
    const entity::PassiveAnimalEntity& dragon) const {
    // Approximate Java's partHead: ~6 blocks ahead of the body centre,
    // mid-body height (our y is feet-based, Java's is body-centre).
    const Math::Vec3d fwd = forwardVec(dragon);
    return Math::Vec3d(dragon.getX() + fwd.x * 6.0, dragon.getY() + 3.0,
                      dragon.getZ() + fwd.z * 6.0);
}

std::array<EnderDragonBrain::PartAnchor, 8>
EnderDragonBrain::partAnchors(
    const entity::PassiveAnimalEntity& dragon) const {
    // Java tickMovement places the parts from the yaw/history ring:
    // head/neck ~6/5.5 ahead, wings +-4.5 to the sides at +2, tails
    // trailing the flight path. The history ring isn't tracked
    // server-side, so tails approximate straight behind; blast damage
    // only needs each anchor within a block or two.
    const Math::Vec3d fwd = forwardVec(dragon);
    const double yaw = dragon.getYaw() * (kPi / 180.0);
    // Horizontal perpendicular to forwardVec (same convention as the
    // wing offsets in Java tickMovement).
    const Math::Vec3d side(std::cos(yaw), 0.0, std::sin(yaw));
    const double x = dragon.getX(), y = dragon.getY(), z = dragon.getZ();
    const Math::Vec3d head = headPos(dragon);
    return {{
        {head, true},                                            // head
        {{x + fwd.x * 5.0, y + 3.0, z + fwd.z * 5.0}, false},     // neck
        {{x, y + 1.5, z}, false},                                // body
        {{x - fwd.x * 5.0, y + 1.0, z - fwd.z * 5.0}, false},     // tail1
        {{x - fwd.x * 9.0, y + 0.5, z - fwd.z * 9.0}, false},     // tail2
        {{x - fwd.x * 13.0, y + 0.0, z - fwd.z * 13.0}, false},   // tail3
        {{x + side.x * 4.5, y + 2.0, z + side.z * 4.5}, false},   // wingRight
        {{x - side.x * 4.5, y + 2.0, z - side.z * 4.5}, false},   // wingLeft
    }};
}

// ---------------------------------------------------------------------
// Phase management
// ---------------------------------------------------------------------

bool EnderDragonBrain::phaseSitting() const {
    // Java Phase.method_6848: AbstractSittingPhase returns true and
    // HoverPhase overrides it true; everything else false.
    return phase_ == DragonPhase::kSittingFlaming ||
           phase_ == DragonPhase::kSittingScanning ||
           phase_ == DragonPhase::kSittingAttacking ||
           phase_ == DragonPhase::kHover;
}

void EnderDragonBrain::setPhase(entity::PassiveAnimalEntity& dragon,
                                const DragonFightHooks& hooks,
                                DragonPhase phase) {
    if (phase_ == phase) return;
    endPhase(hooks);
    phase_ = phase;
    phaseTicks_ = 0;
    sittingTicks_ = 0;
    beginPhase(dragon, hooks);
}

void EnderDragonBrain::beginPhase(entity::PassiveAnimalEntity& dragon,
                                  const DragonFightHooks& hooks) {
    path_.clear();
    pathPos_ = 0;
    hasTarget_ = false;
    switch (phase_) {
        case DragonPhase::kHoldingPattern:
            // Java beginPhase: path/target cleared (done above).
            break;
        case DragonPhase::kStrafePlayer:
            strafeLockTicks_ = 0;
            strafeOverheadMode_ = false;
            strafeHasPlayer_ = false;
            break;
        case DragonPhase::kLandingApproach:
            break;
        case DragonPhase::kLanding:
            landingTargetValid_ = false;
            break;
        case DragonPhase::kTakeoff:
            takeoffFirstTick_ = true;
            break;
        case DragonPhase::kSittingFlaming:
            ++flameCount_;   // Java beginPhase: ++field_7052
            flameCloudId_ = -1;
            break;
        case DragonPhase::kSittingScanning:
        case DragonPhase::kSittingAttacking:
            break;
        case DragonPhase::kChargingPlayer:
            chargeStuckTicks_ = 0;
            break;
        case DragonPhase::kDying:
            dyingTargetValid_ = false;
            dyingBestD2_ = -1.0;
            dyingStallTicks_ = 0;
            break;
        case DragonPhase::kHover:
            hoverTarget_ = Math::Vec3d(dragon.getX(), dragon.getY(),
                                       dragon.getZ());
            hoverTargetValid_ = true;
            target_ = hoverTarget_;
            hasTarget_ = true;
            break;
        default:
            break;
    }
    (void)hooks;
}

void EnderDragonBrain::endPhase(const DragonFightHooks& hooks) {
    // Java AbstractSittingPhase/SittingFlamingPhase.endPhase removes the
    // lingering breath cloud when the phase ends early.
    if (flameCloudId_ >= 0 && hooks.removeBreathCloud) {
        hooks.removeBreathCloud(flameCloudId_);
    }
    flameCloudId_ = -1;
}

void EnderDragonBrain::strafeAcquire(entity::PassiveAnimalEntity& dragon,
                                     const Math::Vec3d& playerPos,
                                     const DragonFightHooks& hooks) {
    // Java StrafePlayerPhase.method_6862: store the target player and
    // path from the nearest node to the node above them.
    strafeHasPlayer_ = true;
    strafePlayerPos_ = playerPos;
    strafeLockTicks_ = 0;
    const int start = nodeIndexAt(dragon.getX(), dragon.getY(), dragon.getZ(),
                                  hooks);
    // Java method_6862: goal = node nearest the player's actual
    // position; the custom path end is (floor(px), floor(py+g),
    // floor(pz)) where g is the hover offset.
    const int goal = nodeIndexAt(playerPos.x, playerPos.y, playerPos.z,
                                 hooks);
    // Java method_6862: d/e use floor(playerX/Z), not the raw position.
    const double dx = std::floor(playerPos.x) - dragon.getX();
    const double dz = std::floor(playerPos.z) - dragon.getZ();
    const double h = std::sqrt(dx * dx + dz * dz);
    const double g = std::min(0.4 + h / 80.0 - 1.0, 10.0);
    const double ty = playerPos.y + g;
    const PathNode endNode{std::floor(playerPos.x),
                           std::floor(ty),
                           std::floor(playerPos.z)};
    path_ = findPath(start, goal, hooks, endNode);
    pathPos_ = path_.empty() ? 0 : 1;
    advancePathTarget(hooks);
}

// ---------------------------------------------------------------------
// Main tick
// ---------------------------------------------------------------------

void EnderDragonBrain::tick(entity::PassiveAnimalEntity& dragon,
                            const DragonFightHooks& hooks) {
    buildNodes(hooks);
    tickCrystalHeal(dragon, hooks);

    // Java tickMovement: phase.serverTick(), and when the phase changed
    // mid-tick the new phase's serverTick runs once more.
    const DragonPhase before = phase_;
    switch (phase_) {
        case DragonPhase::kHoldingPattern:   tickHoldingPattern(dragon, hooks); break;
        case DragonPhase::kStrafePlayer:     tickStrafePlayer(dragon, hooks); break;
        case DragonPhase::kLandingApproach:  tickLandingApproach(dragon, hooks); break;
        case DragonPhase::kLanding:          tickLanding(dragon, hooks); break;
        case DragonPhase::kTakeoff:          tickTakeoff(dragon, hooks); break;
        case DragonPhase::kSittingFlaming:   tickSittingFlaming(dragon, hooks); break;
        case DragonPhase::kSittingScanning:  tickSittingScanning(dragon, hooks); break;
        case DragonPhase::kSittingAttacking: tickSittingAttacking(dragon, hooks); break;
        case DragonPhase::kChargingPlayer:   tickChargingPlayer(dragon, hooks); break;
        case DragonPhase::kDying:            tickDying(dragon, hooks); break;
        case DragonPhase::kHover:            tickHover(dragon, hooks); break;
        default: break;
    }
    if (phase_ != before) {
        switch (phase_) {
            case DragonPhase::kHoldingPattern:   tickHoldingPattern(dragon, hooks); break;
            case DragonPhase::kStrafePlayer:     tickStrafePlayer(dragon, hooks); break;
            case DragonPhase::kLandingApproach:  tickLandingApproach(dragon, hooks); break;
            case DragonPhase::kLanding:          tickLanding(dragon, hooks); break;
            case DragonPhase::kTakeoff:          tickTakeoff(dragon, hooks); break;
            case DragonPhase::kSittingFlaming:   tickSittingFlaming(dragon, hooks); break;
            case DragonPhase::kSittingScanning:  tickSittingScanning(dragon, hooks); break;
            case DragonPhase::kSittingAttacking: tickSittingAttacking(dragon, hooks); break;
            case DragonPhase::kChargingPlayer:   tickChargingPlayer(dragon, hooks); break;
            case DragonPhase::kDying:            tickDying(dragon, hooks); break;
            case DragonPhase::kHover:            tickHover(dragon, hooks); break;
            default: break;
        }
    }

    moveToward(dragon, hooks);
}

void EnderDragonBrain::moveToward(entity::PassiveAnimalEntity& dragon,
                                  const DragonFightHooks& hooks) {
    // Java tickMovement: when phase.getTarget() is null the whole
    // movement block is skipped — position, velocity and yaw momentum
    // all stay untouched (sitting phases perch in place).
    if (!hasTarget_) return;

    const double px = dragon.getX();
    const double py = dragon.getY();
    const double pz = dragon.getZ();
    const double ex = target_.x - px;
    const double ey0 = target_.y - py;
    const double ez = target_.z - pz;
    const double l = ex * ex + ey0 * ey0 + ez * ez;
    if (l < 1.0e-12) return;

    // Vertical approach: clamp rise-per-horizontal-distance by the
    // phase's max Y acceleration, then add Java's 0.01 velocity kick.
    const double maxYA = maxYAcceleration(phase_);
    const double horizDist = std::sqrt(ex * ex + ez * ez);
    double jy = ey0;
    if (horizDist > 0.0) {
        jy = std::clamp(ey0 / horizDist, -maxYA, maxYA);
    }
    velocity_.y += jy * 0.01;

    // Java yaw is our yaw + 180°: Java's forward vector is (sin,-cos)
    // while ours is (-sin,cos). Converting keeps every trig term below
    // verbatim from EnderDragonEntity.tickMovement.
    double javaYawDeg = wrapDegrees(dragon.getYaw() + 180.0);
    const double javaYawRad = javaYawDeg * (kPi / 180.0);

    // Yaw error to the target, clamped to ±50degrees like Java.
    const double o = std::clamp(
        wrapDegrees(180.0 - std::atan2(ex, ez) * 180.0 / kPi - javaYawDeg),
        -50.0, 50.0);

    // vec3d3: normalized direction to the target (unclamped ey0).
    const double invL = 1.0 / std::sqrt(l);
    const double tx = ex * invL, ty = ey0 * invL, tz = ez * invL;

    // vec3d4: facing estimate — yaw direction carrying current vy.
    // Its sqrt(length) is sqrt(1+vy) so it can never degenerate.
    double fx = std::sin(javaYawRad);
    double fy = velocity_.y;
    double fz = -std::cos(javaYawRad);
    const double flen = std::sqrt(fx * fx + fy * fy + fz * fz);
    fx /= flen; fy /= flen; fz /= flen;

    // Alignment p in [0,1]: 1 when flying straight at the target.
    const double p = std::max((fx * tx + fy * ty + fz * tz + 0.5) / 1.5, 0.0);

    // Yaw momentum (Java field_20865): turns sharply when slow and
    // sluggishly when fast via method_6847.
    const double horizSpeed = std::sqrt(velocity_.x * velocity_.x +
                                        velocity_.z * velocity_.z);
    yawMomentum_ = static_cast<float>(yawMomentum_ * 0.8 +
        o * yawSteerFactor(phase_, horizSpeed));
    javaYawDeg = wrapDegrees(javaYawDeg + yawMomentum_ * 0.1);
    const double newYawRad = javaYawDeg * (kPi / 180.0);

    // Horizontal thrust along the NEW facing: 0.06*(p*q + (1-q))
    // where q = 2/(l+1) shrinks with distance — near-full thrust close
    // in, gentle correction far away. This is what produces vanilla's
    // emergent cruise/charge speeds.
    const double q = 2.0 / (l + 1.0);
    const double thrust = 0.06 * (p * q + (1.0 - q));
    velocity_.x += thrust * std::sin(newYawRad);
    velocity_.z += -thrust * std::cos(newYawRad);

    const double nx = px + velocity_.x;
    const double ny = py + velocity_.y;
    const double nz = pz + velocity_.z;

    // Post-move drag (Java setVelocity(vel.multiply(s, 0.91, s))):
    // horizontal factor follows velocity/facing alignment, vertical
    // is a flat 0.91.
    const double velLenSq = velocity_.x * velocity_.x +
                            velocity_.y * velocity_.y +
                            velocity_.z * velocity_.z;
    double dragDot = 0.0;
    if (velLenSq > 1.0e-12) {
        const double inv = 1.0 / std::sqrt(velLenSq);
        dragDot = velocity_.x * inv * fx + velocity_.y * inv * fy +
                  velocity_.z * inv * fz;
    }
    const double s = 0.8 + 0.15 * (dragDot + 1.0) / 2.0;
    velocity_.x *= s;
    velocity_.y *= 0.91;
    velocity_.z *= s;

    const float yaw = static_cast<float>(wrapDegrees(javaYawDeg - 180.0));
    dragon.setPosition(nx, ny, nz, yaw, dragon.getPitch());

    // Java method_6821: every tick the dragon destroys breakable blocks
    // inside its head/neck/body volume (skipped entirely when
    // MOB_GRIEFING is off or the block is in the dragon_immune tag).
    if (hooks.mobGriefing && hooks.mobGriefing() && hooks.getBlock &&
        hooks.setBlock) {
        const int x0 = static_cast<int>(std::floor(nx - 5.0));
        const int x1 = static_cast<int>(std::floor(nx + 5.0));
        const int y0 = static_cast<int>(std::floor(ny - 1.0));
        const int y1 = static_cast<int>(std::floor(ny + 4.0));
        const int z0 = static_cast<int>(std::floor(nz - 5.0));
        const int z1 = static_cast<int>(std::floor(nz + 5.0));
        for (int bx = x0; bx <= x1; ++bx)
            for (int by = y0; by <= y1; ++by)
                for (int bz = z0; bz <= z1; ++bz) {
                    const std::uint16_t id = hooks.getBlock(bx, by, bz);
                    if (id == 0) continue;
                    const auto& def =
                        ::block::Blocks::fromRawId(id);
                    // Java BlockTags.DRAGON_IMMUNE: bedrock, obsidian, the
                    // End portal blocks, barriers and command/structure
                    // blocks — plus anything with negative hardness.
                    static const char* kImmune[] = {
                        "minecraft:bedrock", "minecraft:obsidian",
                        "minecraft:end_portal",
                        "minecraft:end_portal_frame", "minecraft:barrier",
                        "minecraft:command_block",
                        "minecraft:chain_command_block",
                        "minecraft:repeating_command_block",
                        "minecraft:structure_block", "minecraft:jigsaw",
                    };
                    bool immune = false;
                    for (const char* name : kImmune) {
                        if (def.name == name) { immune = true; break; }
                    }
                    if (immune) continue;
                    if (::block::Blocks::getHardness(
                            static_cast<::block::BlockId>(id)) < 0.0f)
                        continue;
                    hooks.setBlock(bx, by, bz, 0);
                }
    }

    // Java method_6825/6827: while airborne (not sitting) the dragon's
    // wings deal 5 damage and its head/neck deal 10 to entities it
    // sweeps through — approximated against the player.
    if (!phaseSitting() && hooks.hurtPlayer && hooks.playerPos &&
        pushDamageCooldown_ <= 0) {
        const auto player = hooks.playerPos();
        if (player && !(hooks.playerInvulnerable &&
                        hooks.playerInvulnerable())) {
            const Math::Vec3d head = headPos(dragon);
            const double hdx = player->x - head.x;
            const double hdy = (player->y + 1.0) - head.y;
            const double hdz = player->z - head.z;
            const double bodyX = nx, bodyY = ny + 2.0, bodyZ = nz;
            const double bdx = player->x - bodyX;
            const double bdy = (player->y + 1.0) - bodyY;
            const double bdz = player->z - bodyZ;
            const double hd2 = hdx * hdx + hdy * hdy + hdz * hdz;
            const double bd2 = bdx * bdx + bdy * bdy + bdz * bdz;
            if (hd2 < 16.0) {
                hooks.hurtPlayer(10.0f, head.x, head.z);   // method_6827 head/neck
                pushDamageCooldown_ = 10;
            } else if (bd2 < 49.0) {
                hooks.hurtPlayer(5.0f, bodyX, bodyZ);      // method_6825 wings
                pushDamageCooldown_ = 10;
            }
        }
    }
    if (pushDamageCooldown_ > 0) --pushDamageCooldown_;
}

// ---------------------------------------------------------------------
// Phase ticks
// ---------------------------------------------------------------------

void EnderDragonBrain::tickHoldingPattern(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java HoldingPatternPhase.serverTick: repick when the target is
    // reached (<10 blocks), too far (>150) or on collision (n/a).
    if (!hasTarget_ || dist2(target_.x, target_.y, target_.z,
                             dragon.getX(), dragon.getY(), dragon.getZ()) < 100.0 ||
        dist2(target_.x, target_.y, target_.z,
             dragon.getX(), dragon.getY(), dragon.getZ()) > 22500.0) {
        // Java method_6841.
        if (!path_.empty() && pathFinished()) {
            const int alive = hooks.aliveEndCrystals ? hooks.aliveEndCrystals() : 0;
            // 1/(aliveCrystals+3) chance per finished path to land.
            if (static_cast<int>(rng_() % static_cast<unsigned>(alive + 3)) == 0) {
                setPhase(dragon, hooks, DragonPhase::kLandingApproach);
                return;
            }
            // Maybe strafe: PLAYERS_IN_RANGE_PREDICATE gates the roll —
            // the player must be within 64 blocks of the portal top.
            const Math::Vec3d portal = fountainTop(hooks);
            // PLAYERS_IN_RANGE_PREDICATE measures from the raw block
            // pos; the /512 term uses getSquaredDistance(center=true).
            const double portalCx = portal.x + 0.5;
            const double portalCy = portal.y + 0.5;
            const double portalCz = portal.z + 0.5;
            if (hooks.playerPos && hooks.playerInvulnerable) {
                const auto player = hooks.playerPos();
                if (player && !hooks.playerInvulnerable() &&
                    dist2(portal.x, portal.y, portal.z,
                          player->x, player->y, player->z) <= 64.0 * 64.0) {
                    const double d = dist2(portalCx, portalCy, portalCz,
                                           player->x, player->y,
                                           player->z) / 512.0;
                    const int boundA = std::abs(static_cast<int>(d)) + 2;
                    const bool passA = static_cast<int>(rng_() % boundA) != 0;
                    const bool passB = static_cast<int>(rng_() % (alive + 2)) != 0;
                    if (!(passA && passB)) {
                        setPhase(dragon, hooks, DragonPhase::kStrafePlayer);
                        strafeAcquire(dragon, *player, hooks);
                        return;
                    }
                }
            }
        }
        if (path_.empty() || pathFinished()) {
            repathOrbit(dragon, orbitFlipHolding_, false, hooks);
        } else {
            advancePathTarget(hooks);
        }
    }
}

void EnderDragonBrain::tickStrafePlayer(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java StrafePlayerPhase.serverTick.
    if (!strafeHasPlayer_ || !hooks.playerPos) {
        setPhase(dragon, hooks, DragonPhase::kHoldingPattern);
        return;
    }
    const auto player = hooks.playerPos();
    if (!player) {
        setPhase(dragon, hooks, DragonPhase::kHoldingPattern);
        return;
    }
    strafePlayerPos_ = *player;

    const double px = player->x, py = player->y, pz = player->z;

    // Path finished -> track a point above the player's head directly.
    // Java only does this while field_7059 != null && isFinished(); a
    // null path leaves target null so method_6860 retries findPath.
    if (!path_.empty() && pathFinished()) strafeOverheadMode_ = true;
    if (strafeOverheadMode_) {
        const double dx = px - dragon.getX();
        const double dz = pz - dragon.getZ();
        const double h = std::sqrt(dx * dx + dz * dz);
        const double g = std::min(0.4 + h / 80.0 - 1.0, 10.0);
        target_ = Math::Vec3d(px, py + g, pz);
        hasTarget_ = true;
    }
    // Repath when the current target is reached or left far behind
    // (Java method_6860 — advances within an existing path too).
    if (hasTarget_) {
        const double d2 = dist2(target_.x, target_.y, target_.z,
                                dragon.getX(), dragon.getY(), dragon.getZ());
        if (d2 < 100.0 || d2 > 22500.0) {
            if (path_.empty() || pathFinished()) {
                repathOrbit(dragon, orbitFlipStrafe_, true, hooks);
                strafeOverheadMode_ = false;
            } else {
                advancePathTarget(hooks);
            }
        }
    } else if (path_.empty() || pathFinished()) {
        repathOrbit(dragon, orbitFlipStrafe_, true, hooks);
        strafeOverheadMode_ = false;
    }

    // Dragon fireball: Java field_7062.squaredDistanceTo(dragon) < 4096
    // — plain entity positions, no head/body offsets.
    const double pdx = px - dragon.getX();
    const double pdy = py - dragon.getY();
    const double pdz = pz - dragon.getZ();
    const double pd2 = pdx * pdx + pdy * pdy + pdz * pdz;
    if (pd2 < 4096.0) {
        const Math::Vec3d head = headPos(dragon);
        bool canSee = true;
        if (hooks.losClear) {
            canSee = hooks.losClear(head.x, head.y, head.z,
                                    px, py + 0.9, pz);
        }
        if (canSee) {
            ++strafeLockTicks_;
            // Java StrafePlayerPhase: the aim vector is literally
            // (sin(yaw), -cos(yaw)) — the negated forward — and the shot
            // fires when the player sits within 10 degrees of it.
            const double yawRad = dragon.getYaw() * (kPi / 180.0);
            const double jx = std::sin(yawRad);
            const double jz = -std::cos(yawRad);
            double ldx = px - dragon.getX();
            double ldz = pz - dragon.getZ();
            const double llen = std::sqrt(ldx * ldx + ldz * ldz);
            if (llen > 1.0e-6) {
                ldx /= llen; ldz /= llen;
                double dot = jx * ldx + jz * ldz;
                dot = std::clamp(dot, -1.0, 1.0);
                const double angle = std::acos(dot) * 180.0 / kPi + 0.5;
                if (strafeLockTicks_ >= 5 && angle >= 0.0 && angle < 10.0) {
                    // Spawn the fireball just ahead of the head, aimed
                    // at the player's chest (Java DragonFireballEntity).
                    const double ox = px - head.x;
                    const double oy = (py + 0.9) - head.y;
                    const double oz = pz - head.z;
                    const double olen = std::sqrt(ox * ox + oy * oy + oz * oz);
                    if (olen > 1.0e-6 && hooks.spawnFireball) {
                        const double spd = 0.6;
                        // Java: spawn 1 block behind the head along the
                        // rotation vector (partHead - forward*1).
                        const Math::Vec3d fwd = forwardVec(dragon);
                        const double sx = head.x - fwd.x * 1.0;
                        const double sy = head.y;
                        const double sz = head.z - fwd.z * 1.0;
                        hooks.spawnFireball(sx, sy, sz,
                                            ox / olen * spd,
                                            oy / olen * spd,
                                            oz / olen * spd);
                    }
                    strafeLockTicks_ = 0;
                    // Java: finish the path, resume holding pattern.
                    path_.clear();
                    pathPos_ = 0;
                    setPhase(dragon, hooks, DragonPhase::kHoldingPattern);
                    return;
                }
            }
        } else if (strafeLockTicks_ > 0) {
            --strafeLockTicks_;
        }
    } else if (strafeLockTicks_ > 0) {
        --strafeLockTicks_;
    }
}

void EnderDragonBrain::tickLandingApproach(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java LandingApproachPhase: path to the portal-top node, then
    // LANDING once the path is consumed.
    if (!hasTarget_ ||
        dist2(target_.x, target_.y, target_.z,
             dragon.getX(), dragon.getY(), dragon.getZ()) < 100.0 ||
        dist2(target_.x, target_.y, target_.z,
             dragon.getX(), dragon.getY(), dragon.getZ()) > 22500.0) {
        // Java method_6844.
        if (path_.empty() || pathFinished()) {
            const int start = nodeIndexAt(dragon.getX(), dragon.getY(),
                                          dragon.getZ(), hooks);
            const Math::Vec3d portal = fountainTop(hooks);
            int goal;
            PathNode endNode{portal.x, portal.y, portal.z};
            // PLAYERS_IN_RANGE_PREDICATE: 128 blocks from the portal top.
            bool playerInRange = false;
            Math::Vec3d playerPos{};
            if (hooks.playerPos) {
                const auto player = hooks.playerPos();
                if (player &&
                    dist2(portal.x + 0.5, portal.y + 0.5, portal.z + 0.5,
                          player->x, player->y, player->z) <=
                        128.0 * 128.0) {
                    playerInRange = true;
                    playerPos = *player;
                }
            }
            if (playerInRange) {
                // Node 40 blocks out from the player, opposite their
                // direction from the portal (Java method_6822 args).
                const double vx = playerPos.x, vz = playerPos.z;
                const double vl = std::sqrt(vx * vx + vz * vz);
                if (vl > 1.0e-6) {
                    goal = nodeIndexAt(-vx / vl * 40.0, 105.0,
                                       -vz / vl * 40.0, hooks);
                } else {
                    goal = nodeIndexAt(40.0, portal.y, 0.0, hooks);
                }
            } else {
                goal = nodeIndexAt(40.0, portal.y, 0.0, hooks);
            }
            path_ = findPath(start, goal, hooks, endNode);
            pathPos_ = path_.empty() ? 0 : 1;
        }
        advancePathTarget(hooks);
        if (!path_.empty() && pathFinished()) {
            setPhase(dragon, hooks, DragonPhase::kLanding);
            return;
        }
    }
}

void EnderDragonBrain::tickLanding(entity::PassiveAnimalEntity& dragon,
                                   const DragonFightHooks& hooks) {
    // Java LandingPhase: aim at the fountain top; within 1 block ->
    // reset the flame counter and enter SITTING_SCANNING.
    if (!landingTargetValid_) {
        const Math::Vec3d top = fountainTop(hooks);
        // Our y is feet-based (Java's is body-centre): rest on top of
        // the highest solid block.
        landingTarget_ = Math::Vec3d(top.x, top.y + 1.0, top.z);
        landingTargetValid_ = true;
    }
    target_ = landingTarget_;
    hasTarget_ = true;
    if (dist2(landingTarget_.x, landingTarget_.y, landingTarget_.z,
              dragon.getX(), dragon.getY(), dragon.getZ()) < 1.0) {
        flameCount_ = 0;   // Java SittingFlamingPhase.method_6857
        setPhase(dragon, hooks, DragonPhase::kSittingScanning);
    }
}

void EnderDragonBrain::tickTakeoff(entity::PassiveAnimalEntity& dragon,
                                   const DragonFightHooks& hooks) {
    // Java TakeoffPhase: pick a path away from the fountain once, then
    // resume the holding pattern once 10+ blocks from the portal top.
    // Java: `field_7056 || field_7054 == null` — a failed findPath
    // (empty path_) retries method_6858 every tick until one succeeds.
    if (takeoffFirstTick_ || path_.empty()) {
        takeoffFirstTick_ = false;
        // method_6858: node behind the dragon's facing at y=105.
        const Math::Vec3d fwd = forwardVec(dragon);
        const int start = nodeIndexAt(dragon.getX(), dragon.getY(),
                                      dragon.getZ(), hooks);
        int goal = nodeIndexAt(-fwd.x * 40.0, 105.0, -fwd.z * 40.0, hooks);
        const int alive = hooks.aliveEndCrystals ? hooks.aliveEndCrystals() : 0;
        if (alive <= 0) {
            goal -= 12;
            goal &= 7;
            goal += 12;
        } else {
            goal %= 12;
            if (goal < 0) goal += 12;
        }
        path_ = findPath(start, goal, hooks, std::nullopt);
        pathPos_ = path_.empty() ? 0 : 1;
        advancePathTarget(hooks);
    } else {
        const Math::Vec3d portal = fountainTop(hooks);
        if (dist2(portal.x, portal.y + 1.0, portal.z,
                  dragon.getX(), dragon.getY(), dragon.getZ()) > 100.0) {
            setPhase(dragon, hooks, DragonPhase::kHoldingPattern);
        }
    }
}

void EnderDragonBrain::tickSittingScanning(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java SittingScanningPhase: track a player within 20 blocks (and
    // |dy| <= 10); after 25 ticks of sight -> SITTING_ATTACKING; after
    // 100 ticks alone -> TAKEOFF (+ CHARGING_PLAYER at a far player).
    // Java CLOSE_PLAYER_PREDICATE: within 20 blocks and |dy| <= 10 of
    // the dragon — no invulnerable/spectator exclusions in the
    // predicate itself.
    ++sittingTicks_;
    Math::Vec3d closePlayer{};
    bool hasClose = false;
    if (hooks.playerPos) {
        const auto player = hooks.playerPos();
        if (player &&
            dist2(player->x, player->y, player->z,
                  dragon.getX(), dragon.getY(), dragon.getZ()) <= 20.0 * 20.0 &&
            std::abs(player->y - dragon.getY()) <= 10.0) {
            closePlayer = *player;
            hasClose = true;
        }
    }
    if (hasClose) {
        if (sittingTicks_ > 25) {
            setPhase(dragon, hooks, DragonPhase::kSittingAttacking);
            return;
        }
        // Java SittingScanningPhase yaw steering, verbatim: only steer
        // when the player is outside the ~10° cone of the dragon's aim
        // vector; the turn is an accumulated momentum (field_20865)
        // scaled by 0.7/(clampedDist * rawDist), then yaw += momentum.
        const double javaYawDeg = wrapDegrees(dragon.getYaw() + 180.0);
        const double jx = std::sin(javaYawDeg * (kPi / 180.0));
        const double jz = -std::cos(javaYawDeg * (kPi / 180.0));
        // Cone test is against the dragon BODY position (Java
        // vec3d uses dragon.getX/Z); only the steering offsets below
        // use partHead.
        const double cdx = closePlayer.x - dragon.getX();
        const double cdz = closePlayer.z - dragon.getZ();
        const double cp = std::sqrt(cdx * cdx + cdz * cdz);
        if (cp > 1.0e-6) {
            double dot = (jx * cdx + jz * cdz) / cp;
            dot = std::clamp(dot, -1.0, 1.0);
            const double cone = std::acos(dot) * 180.0 / kPi + 0.5;
            if (cone < 0.0 || cone > 10.0) {
                const Math::Vec3d head = headPos(dragon);
                const double d = closePlayer.x - head.x;
                const double e = closePlayer.z - head.z;
                const double h = std::clamp(
                    wrapDegrees(180.0 -
                                std::atan2(d, e) * 180.0 / kPi -
                                javaYawDeg),
                    -100.0, 100.0);
                yawMomentum_ *= 0.8f;
                // Java: j = i = sqrt(d²+e²)+1 (unclamped), then i is
                // capped at 40 — the divisor uses BOTH values.
                const double raw = std::sqrt(d * d + e * e) + 1.0;
                const double clamped = std::min(raw, 40.0);
                yawMomentum_ = static_cast<float>(
                    yawMomentum_ + h * (0.7 / clamped / raw));
                const float yaw = static_cast<float>(wrapDegrees(
                    dragon.getYaw() + yawMomentum_));
                dragon.setPosition(dragon.getX(), dragon.getY(),
                                   dragon.getZ(), yaw, dragon.getPitch());
            }
        }
        return;
    }
    if (sittingTicks_ >= 100) {
        // Java: TAKEOFF unconditionally; CHARGING_PLAYER only when a
        // player within 150 blocks exists (PLAYER_WITHIN_RANGE_PREDICATE).
        setPhase(dragon, hooks, DragonPhase::kTakeoff);
        const auto player = hooks.playerPos ? hooks.playerPos() : std::nullopt;
        if (player &&
            dist2(player->x, player->y, player->z,
                  dragon.getX(), dragon.getY(), dragon.getZ()) <= 150.0 * 150.0) {
            setPhase(dragon, hooks, DragonPhase::kChargingPlayer);
            chargeTarget_ = *player;
            chargeHasTarget_ = true;
            chargeHitCooldown_ = 0;
        }
    }
}

void EnderDragonBrain::tickSittingAttacking(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java SittingAttackingPhase: 40 ticks of growling, then flame.
    if (sittingTicks_++ >= 40) {
        setPhase(dragon, hooks, DragonPhase::kSittingFlaming);
    }
    (void)dragon;
}

void EnderDragonBrain::tickSittingFlaming(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java SittingFlamingPhase: at tick 10 spawn the lingering dragon-
    // breath cloud 2.5 blocks in front of the head on the ground;
    // after 200 ticks take off (>=4 flames) or scan again.
    ++sittingTicks_;
    if (sittingTicks_ == 10 && hooks.spawnBreathCloud) {
        const Math::Vec3d head = headPos(dragon);
        const Math::Vec3d fwd = forwardVec(dragon);
        const double cx = head.x + fwd.x * 2.5;
        const double cz = head.z + fwd.z * 2.5;
        // Java scans down from head height to the first non-air block.
        double cy = head.y;
        if (hooks.getBlock) {
            int y = static_cast<int>(std::floor(cy));
            const int bx = static_cast<int>(std::floor(cx));
            const int bz = static_cast<int>(std::floor(cz));
            while (y > 0 && hooks.getBlock(bx, y, bz) ==
                              static_cast<std::uint16_t>(0)) {
                --y;
            }
            cy = static_cast<double>(y) + 1.0;
        }
        // Radius 5, no growth, 200 ticks, Instant Damage amp 0 -> 3 dmg.
        flameCloudId_ = hooks.spawnBreathCloud(cx, cy, cz, 5.0f, 0.0f,
                                               200, 3.0f);
    }
    if (sittingTicks_ >= 200) {
        if (flameCount_ >= 4) {
            setPhase(dragon, hooks, DragonPhase::kTakeoff);
        } else {
            setPhase(dragon, hooks, DragonPhase::kSittingScanning);
        }
    }
}

void EnderDragonBrain::tickChargingPlayer(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Java ChargingPlayerPhase: dive at the fixed target; abort to
    // HOLDING_PATTERN after ~10 ticks stuck out of range.
    if (!chargeHasTarget_) {
        setPhase(dragon, hooks, DragonPhase::kHoldingPattern);
        return;
    }
    if (chargeStuckTicks_ > 0 && chargeStuckTicks_++ >= 10) {
        setPhase(dragon, hooks, DragonPhase::kHoldingPattern);
        return;
    }
    const double d2 = dist2(chargeTarget_.x, chargeTarget_.y, chargeTarget_.z,
                            dragon.getX(), dragon.getY(), dragon.getZ());
    // Java also counts horizontalCollision/verticalCollision toward the
    // abort counter; dragonCollides is our collision approximation.
    if (d2 < 100.0 || d2 > 22500.0 || dragonCollides(dragon, hooks)) {
        ++chargeStuckTicks_;
    }
    target_ = chargeTarget_;
    hasTarget_ = true;

    // Contact damage while the charge connects (Java's part-head/neck
    // hitboxes deal 10; approximated as a proximity check).
    const bool invulnerable =
        hooks.playerInvulnerable && hooks.playerInvulnerable();
    if (chargeHitCooldown_ > 0) --chargeHitCooldown_;
    if (hooks.playerPos && !invulnerable && chargeHitCooldown_ == 0) {
        const auto player = hooks.playerPos();
        if (player) {
            const double pdx = player->x - dragon.getX();
            const double pdz = player->z - dragon.getZ();
            if (pdx * pdx + pdz * pdz < 16.0 &&
                player->y > dragon.getY() - 2.0 &&
                player->y < dragon.getY() + 8.0) {
                chargeHitCooldown_ = 10;
                hooks.hurtPlayer(10.0f, dragon.getX(), dragon.getZ());
            }
        }
    }
}

void EnderDragonBrain::tickDying(entity::PassiveAnimalEntity& dragon,
                                 const DragonFightHooks& hooks) {
    // Java DyingPhase: pin health at 1 while diving at the fountain
    // top; once within 10 blocks (or out of range) health hits 0.
    ++phaseTicks_;
    // Java DyingPhase.clientTick: EXPLOSION_EMITTER burst every 10 ticks.
    // The client has no phase brain, so the server relays each burst as
    // an entity-status event anchored at the dragon.
    if ((phaseTicks_ % 10) == 0 && hooks.dyingParticle)
        hooks.dyingParticle(dragon.getId());
    if (!dyingTargetValid_) {
        const Math::Vec3d top = fountainTop(hooks);
        dyingTarget_ = Math::Vec3d(top.x, top.y + 1.0, top.z);
        dyingTargetValid_ = true;
    }
    target_ = dyingTarget_;
    hasTarget_ = true;
    const double d2 = dist2(dyingTarget_.x, dyingTarget_.y, dyingTarget_.z,
                            dragon.getX(), dragon.getY(), dragon.getZ());
    // Java also kills on horizontalCollision/verticalCollision. Our
    // collision-free setPosition movement can orbit the fountain point
    // inside the dead-band (10 < d < 150) where neither distance check
    // fires, so contact with terrain/fountain and a long-dive timeout
    // stand in for the collision Java relies on.
    const bool collided = dragonCollides(dragon, hooks);
    // ~30s: comfortably longer than the worst legit dive (the d2>22500
    // cutoff caps approach distance at ~150 blocks ≈ 300 ticks), so this
    // only fires when the dragon is truly stuck orbiting.
    const bool stuckDive = phaseTicks_ > 600;
    // Orbit-stall kill: if the dragon is inside the dive zone (d2 <
    // 22500, where Java would be approaching) but hasn't gotten 0.5%
    // closer to the fountain for 120 ticks (6s), it is in a stable orbit
    // that Java's collision would have ended — kill it now.
    if (d2 < dyingBestD2_ * 0.995 || dyingBestD2_ < 0.0) {
        dyingBestD2_ = d2;
        dyingStallTicks_ = 0;
    } else {
        ++dyingStallTicks_;
    }
    const bool orbitStuck = dyingStallTicks_ > 120 && d2 < 22500.0;
    if ((phaseTicks_ % 40) == 1) {
        util::Logger::info("[Dragon] dying t=" + std::to_string(phaseTicks_) +
            " pos=(" + std::to_string(dragon.getX()) + "," +
            std::to_string(dragon.getY()) + "," + std::to_string(dragon.getZ()) +
            ") target=(" + std::to_string(dyingTarget_.x) + "," +
            std::to_string(dyingTarget_.y) + "," + std::to_string(dyingTarget_.z) +
            ") d2=" + std::to_string(static_cast<long long>(d2)) +
            " coll=" + (collided ? "1" : "0") +
            " stall=" + std::to_string(dyingStallTicks_) +
            " vel=(" + std::to_string(velocity_.x) + "," +
            std::to_string(velocity_.y) + "," + std::to_string(velocity_.z) + ")");
    }
    if (d2 < 100.0 || d2 > 22500.0 || collided || orbitStuck || stuckDive) {
        dragon.damage(dragon.getHealth());   // -> dead, fight cleanup runs
    } else {
        dragon.setHealth(1.0f);
    }
}

void EnderDragonBrain::tickHover(entity::PassiveAnimalEntity& dragon,
                                 const DragonFightHooks& hooks) {
    // Java HoverPhase: hold position (target = spawn point).
    if (hoverTargetValid_) {
        target_ = hoverTarget_;
        hasTarget_ = true;
    }
    (void)dragon;
    (void)hooks;
}

// ---------------------------------------------------------------------
// Crystal healing (Java method_6830)
// ---------------------------------------------------------------------

void EnderDragonBrain::tickCrystalHeal(
    entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks) {
    // Rescan the nearest living crystal within 32 blocks every 10 ticks;
    // while connected, heal 1 HP per 10 ticks.
    if (++crystalScan_ >= 10) {
        crystalScan_ = 0;
        crystalId_ = -1;
        if (hooks.nearestEndCrystal) {
            const auto found = hooks.nearestEndCrystal(
                dragon.getX(), dragon.getY(), dragon.getZ());
            if (found) crystalId_ = found->first;
        }
    }
    if (crystalId_ >= 0) {
        if (++healTicks_ >= 10) {
            healTicks_ = 0;
            if (dragon.getHealth() < dragon.getMaxHealth()) {
                dragon.setHealth(std::min(dragon.getMaxHealth(),
                                          dragon.getHealth() + 1.0f));
            }
        }
    }
}

// ---------------------------------------------------------------------
// Damage (Java damagePart + Phase.modifyDamageTaken)
// ---------------------------------------------------------------------

void EnderDragonBrain::applyDamage(entity::PassiveAnimalEntity& dragon,
                                   float f, const DragonFightHooks& hooks) {
    // Java damagePart tail: player/explosive sources apply the damage;
    // a killing blow on a non-sitting phase diverts to DYING at 1 HP.
    const bool sitting = phaseSitting();
    const float prev = dragon.getHealth();
    if (prev - f <= 0.0f && !sitting) {
        dragon.setHealth(1.0f);
        setPhase(dragon, hooks, DragonPhase::kDying);
        return;
    }
    dragon.damage(f);
    if (sitting) {
        // Java field_7029: enough sitting damage -> TAKEOFF.
        sittingDamageAccum_ += prev - dragon.getHealth();
        if (sittingDamageAccum_ > 0.25f * dragon.getMaxHealth()) {
            sittingDamageAccum_ = 0.0f;
            setPhase(dragon, hooks, DragonPhase::kTakeoff);
        }
    }
}

bool EnderDragonBrain::damage(entity::PassiveAnimalEntity& dragon,
                              float amount, DamageKind kind,
                              double hitX, double hitY, double hitZ,
                              const DragonFightHooks& hooks, HitPart part) {
    float f = amount;
    const bool sitting = phaseSitting();

    // AbstractSittingPhase.modifyDamageTaken: projectiles are fully
    // negated (Java ignites the projectile entity itself; we simply
    // refuse the hit).
    if (sitting && kind == DamageKind::kProjectile) {
        return false;
    }

    // Part rule (Java damagePart): the head takes full damage, every
    // other part takes f/4 + min(f,1). Callers that know the part
    // (explosions iterate partAnchors) pass it; otherwise guess "head"
    // when the damage source is near the approximated head position.
    if (part == HitPart::kBody) {
        f = f / 4.0f + std::min(f, 1.0f);
    } else if (part == HitPart::kGuess) {
        const Math::Vec3d head = headPos(dragon);
        const double bodyX = dragon.getX();
        const double bodyY = dragon.getY() + 2.5;
        const double bodyZ = dragon.getZ();
        const double dHead = dist2(hitX, hitY, hitZ, head.x, head.y, head.z);
        const double dBody = dist2(hitX, hitY, hitZ, bodyX, bodyY, bodyZ);
        if (dHead > dBody + 4.0) {
            f = f / 4.0f + std::min(f, 1.0f);
        }
    }
    if (f < 0.01f) return false;

    // Java only applies damage from players or explosions; other
    // sources (fire, fall, magic) are ignored entirely.
    if (kind == DamageKind::kOther) return true;

    applyDamage(dragon, f, hooks);
    return true;
}

// ---------------------------------------------------------------------
// Crystal feedback (Java EnderDragonEntity.crystalDestroyed)
// ---------------------------------------------------------------------

void EnderDragonBrain::crystalDestroyed(entity::PassiveAnimalEntity& dragon,
                                        std::int32_t crystalEntityId,
                                        double x, double y, double z,
                                        const DragonFightHooks& hooks) {
    // Shattering the connected crystal deals the head a flat 10
    // (explosion source -> full damage, no part reduction).
    if (crystalEntityId == crystalId_) {
        applyDamage(dragon, 10.0f, hooks);
    }
    // Java: only HoldingPatternPhase.crystalDestroyed reacts — every
    // other phase inherits AbstractPhase's no-op. Never interrupts DYING.
    // Java passes the crystal's attacker with no range check — only
    // !invulnerable gates the strafe.
    if (phase_ != DragonPhase::kHoldingPattern) return;
    if (hooks.playerPos && hooks.playerInvulnerable) {
        const auto player = hooks.playerPos();
        if (player && !hooks.playerInvulnerable()) {
            (void)x; (void)y; (void)z;
            setPhase(dragon, hooks, DragonPhase::kStrafePlayer);
            strafeAcquire(dragon, *player, hooks);
        }
    }
}

} // namespace server
