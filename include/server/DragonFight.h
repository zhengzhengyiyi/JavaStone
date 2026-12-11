#pragma once

#include "entity/PassiveAnimalEntity.h"
#include "util/math/Box.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <vector>

namespace server {

/**
 * EnderDragonBrain — server-side port of Java's EnderDragonEntity
 * PhaseManager and the phase classes in
 * net.minecraft.entity.boss.dragon.phase. One instance per dragon entity,
 * owned by IntegratedServer::dragonMinds_.
 *
 * Java drives the dragon with a velocity-integrating movement model and a
 * 24-node waypoint graph (A* over a bitmask adjacency). This port keeps
 * the same graph, node selection, path search and phase transition logic,
 * but moves the dragon kinematically toward each phase's target point —
 * PassiveAnimalEntity has no free-flight physics.
 *
 * Phase ids match Java's PhaseType registration order.
 */
enum class DragonPhase : int {
    kHoldingPattern = 0,   // PhaseType.HOLDING_PATTERN
    kStrafePlayer,         // STRAFE_PLAYER
    kLandingApproach,      // LANDING_APPROACH
    kLanding,              // LANDING
    kTakeoff,              // TAKEOFF
    kSittingFlaming,       // SITTING_FLAMING
    kSittingScanning,      // SITTING_SCANNING
    kSittingAttacking,     // SITTING_ATTACKING
    kChargingPlayer,       // CHARGING_PLAYER
    kDying,                // DYING
    kHover,                // HOVER
    kCount
};

/**
 * World/player hooks the brain needs, bound once by IntegratedServer.
 * All callbacks may be empty — the brain degrades like Java's null fight.
 */
struct DragonFightHooks {
    // End world block access (generates chunks like ServerWorld::getBlock).
    std::function<std::uint16_t(int, int, int)> getBlock;
    // Non-generating lookup (ServerWorld::getBlockIfLoaded): returns AIR
    // for unloaded chunks — used by collision scans that must not trigger
    // worldgen.
    std::function<std::uint16_t(int, int, int)> getBlockLoaded;
    std::function<bool(int, int, int, std::uint16_t)> setBlock;
    // MOTION_BLOCKING_NO_LEAVES approximation for the 24 waypoint nodes:
    // highest solid non-leaves Y at (x,z), or 0 for open air.
    std::function<int(int, int)> nodeSurfaceY;
    // Same predicate for arbitrary columns (landing/dying targets).
    std::function<int(int, int)> topMotionY;
    // Java EnderDragonFight.getAliveEndCrystals.
    std::function<int()> aliveEndCrystals;
    // Nearest living EnderCrystalEntity within 32 blocks of (x,y,z),
    // like Java's tickWithEndCrystals rescan. Returns {id, pos}.
    std::function<std::optional<std::pair<std::int32_t, Math::Vec3d>>(
        double, double, double)> nearestEndCrystal;
    // Feet position of the player when they are in the End; nullopt
    // otherwise (Java getClosestPlayer over the single player).
    std::function<std::optional<Math::Vec3d>()> playerPos;
    std::function<bool()> playerInvulnerable;
    // Line-of-sight between two points (Java Entity.canSee): true when no
    // solid block intersects the segment.
    std::function<bool(double, double, double,
                       double, double, double)> losClear;
    // Java LivingEntity.damage on the player (armor reduction is the
    // implementation's job). x/z is the damage source's position for
    // Java's takeKnockback direction.
    std::function<void(float, double, double)> hurtPlayer;
    // Queue a dragon_fireball projectile (StrafePlayerPhase fireball).
    // Args: typePos xyz then velocity xyz.
    std::function<void(double, double, double,
                       double, double, double)> spawnFireball;
    // Register a dragon-breath area-effect cloud (SittingFlamingPhase and
    // DragonFireballEntity impacts). Args: x,y,z,radius,radiusGrowth,
    // durationTicks, damagePerHit. Returns a cloud id for removal.
    std::function<int(double, double, double, float, float, int, float)>
        spawnBreathCloud;
    // Remove a previously spawned cloud (AbstractSittingPhase endPhase).
    std::function<void(int)> removeBreathCloud;
    // Java GameRules.MOB_GRIEFING — gates block destruction.
    std::function<bool()> mobGriefing;
    // Java DyingPhase.clientTick: one EXPLOSION_EMITTER particle per call
    // (the brain throttles to every 10 ticks). Relayed as an entity-status
    // event; the client anchors the burst at the dragon's position.
    std::function<void(std::int32_t)> dyingParticle;
};

class EnderDragonBrain {
public:
    explicit EnderDragonBrain(std::int64_t worldSeed);

    // One server tick: crystal heal rescan (Java method_6830), then
    // phase.serverTick() — run twice when the phase changes, like Java's
    // tickMovement — followed by target-seeking movement.
    void tick(entity::PassiveAnimalEntity& dragon, const DragonFightHooks& hooks);

    // Damage kinds mirroring DamageSource categories.
    enum class DamageKind { kMelee, kExplosion, kProjectile, kOther };
    // Which dragon part a hit landed on. Java routes damage through 8
    // EnderDragonPart hitboxes: partHead takes full damage, every other
    // part takes f/4 + min(f,1). Callers that know the part (explosions
    // iterate partAnchors) pass it explicitly; kGuess keeps the
    // head-distance heuristic for melee/projectile hits.
    enum class HitPart { kGuess, kHead, kBody };

    // Java EnderDragonEntity.method_5690: approximate anchor positions
    // of the 8 parts (head, neck, body, tail1-3, wingRight, wingLeft)
    // for blast/melee hit tests. Only the head anchor has isHead set —
    // it is the sole part that takes undiminished damage.
    struct PartAnchor {
        Math::Vec3d pos;
        bool isHead = false;
    };
    std::array<PartAnchor, 8> partAnchors(
        const entity::PassiveAnimalEntity& dragon) const;

    // Java EnderDragonEntity.damagePart + Phase.modifyDamageTaken.
    // hitX/Y/Z is the damage source position used for the head-vs-body
    // part approximation (Java's 8 EnderDragonParts collapse to a
    // head-distance test since we have a single hitbox).
    // Returns true when the hit was accepted (Java damagePart's bool).
    bool damage(entity::PassiveAnimalEntity& dragon, float amount,
                DamageKind kind,
                double hitX, double hitY, double hitZ,
                const DragonFightHooks& hooks,
                HitPart part = HitPart::kGuess);

    // Java EnderDragonEntity.crystalDestroyed + EnderDragonFight.
    // crystalEntityId is the destroyed crystal's entity id.
    void crystalDestroyed(entity::PassiveAnimalEntity& dragon,
                          std::int32_t crystalEntityId,
                          double x, double y, double z,
                          const DragonFightHooks& hooks);

    DragonPhase phase() const { return phase_; }
    // Java Phase.method_6848 — sitting phases hold the perch animation
    // and take no wing damage.
    bool phaseSitting() const;
    // Nearest connected EnderCrystalEntity id for the 32-block heal link
    // (-1 when none), mirroring Java's connectedCrystal rescan.
    std::int32_t connectedCrystalId() const { return crystalId_; }

private:
    struct PathNode {
        double x = 0.0, y = 0.0, z = 0.0;
    };

    // ---- Java EnderDragonEntity pathfinding (method_6818/6822/6833) ----
    void buildNodes(const DragonFightHooks& hooks);
    int nodeIndexAt(double x, double y, double z,
                    const DragonFightHooks& hooks);
    // A* over the bitmask graph; returns node positions start->goal, or a
    // partial path to the closest reachable node like Java's fallback.
    // customEnd appends an explicit final point (strafe/landing).
    std::vector<PathNode> findPath(int from, int to,
                                   const DragonFightHooks& hooks,
                                   const std::optional<PathNode>& customEnd);

    // Waypoint consumption shared by HOLDING_PATTERN / STRAFE_PLAYER /
    // LANDING_APPROACH / TAKEOFF (Java method_6842/6845/6859/6861).
    void advancePathTarget(const DragonFightHooks& hooks);
    bool pathFinished() const { return pathPos_ >= path_.size(); }
    // Shared orbit-node pick (Java method_6841/6860 node math).
    void repathOrbit(entity::PassiveAnimalEntity& dragon, bool& flipFlag,
                     bool crystalsDeadRestrict, const DragonFightHooks& hooks);

    // Java getTopPosition(MOTION_BLOCKING_NO_LEAVES, EndPortalFeature.ORIGIN).
    Math::Vec3d fountainTop(const DragonFightHooks& hooks) const;
    // Approximate partHead position for fireball/cloud spawning.
    Math::Vec3d headPos(const entity::PassiveAnimalEntity& dragon) const;
    // Entity forward vector from yaw (Java getRotationVec, pitch=0):
    // (-sin(yaw), 0, cos(yaw)).
    Math::Vec3d forwardVec(const entity::PassiveAnimalEntity& dragon) const;

    // ---- phase ticks (Java *Phase.serverTick) ----
    void tickHoldingPattern(entity::PassiveAnimalEntity& dragon,
                            const DragonFightHooks& hooks);
    void tickStrafePlayer(entity::PassiveAnimalEntity& dragon,
                          const DragonFightHooks& hooks);
    void tickLandingApproach(entity::PassiveAnimalEntity& dragon,
                             const DragonFightHooks& hooks);
    void tickLanding(entity::PassiveAnimalEntity& dragon,
                     const DragonFightHooks& hooks);
    void tickTakeoff(entity::PassiveAnimalEntity& dragon,
                     const DragonFightHooks& hooks);
    void tickSittingScanning(entity::PassiveAnimalEntity& dragon,
                             const DragonFightHooks& hooks);
    void tickSittingAttacking(entity::PassiveAnimalEntity& dragon,
                              const DragonFightHooks& hooks);
    void tickSittingFlaming(entity::PassiveAnimalEntity& dragon,
                            const DragonFightHooks& hooks);
    void tickChargingPlayer(entity::PassiveAnimalEntity& dragon,
                            const DragonFightHooks& hooks);
    void tickDying(entity::PassiveAnimalEntity& dragon,
                   const DragonFightHooks& hooks);
    void tickHover(entity::PassiveAnimalEntity& dragon,
                   const DragonFightHooks& hooks);

    // Kinematic movement toward the current phase target.
    void moveToward(entity::PassiveAnimalEntity& dragon,
                    const DragonFightHooks& hooks);

    void setPhase(entity::PassiveAnimalEntity& dragon,
                  const DragonFightHooks& hooks, DragonPhase phase);
    void beginPhase(entity::PassiveAnimalEntity& dragon,
                    const DragonFightHooks& hooks);
    void endPhase(const DragonFightHooks& hooks);
    // Health/phase side of damagePart once `f` is computed.
    void applyDamage(entity::PassiveAnimalEntity& dragon, float f,
                     const DragonFightHooks& hooks);
    // StrafePlayerPhase.method_6862 — acquire a player and build the
    // initial path to the node above them.
    void strafeAcquire(entity::PassiveAnimalEntity& dragon,
                       const Math::Vec3d& playerPos,
                       const DragonFightHooks& hooks);
    // Java method_6830 — crystal rescan + heal.
    void tickCrystalHeal(entity::PassiveAnimalEntity& dragon,
                         const DragonFightHooks& hooks);

    std::int64_t worldSeed_;
    std::mt19937 rng_;
    std::uniform_real_distribution<double> randUnit_{0.0, 1.0};

    DragonPhase phase_ = DragonPhase::kHoldingPattern;
    int phaseTicks_ = 0;

    // ---- shared waypoint/path state (Java field_7012/7025/7008) ----
    std::array<PathNode, 24> nodes_{};
    bool nodesBuilt_ = false;
    // Java field_7025 adjacency bitmask, verbatim.
    static constexpr std::uint32_t kNodeLinks[24] = {
        6146, 8197, 8202, 16404, 32808, 32848, 65696, 131392,
        131712, 263424, 526848, 525313, 1581057, 3166214, 2138120,
        6373424, 4358208, 12910976, 9044480, 9706496, 15216640,
        0xD0E000, 11763712, 0x7E0000
    };
    std::vector<PathNode> path_;
    std::size_t pathPos_ = 0;
    // Current phase target (Java Phase.getTarget).
    Math::Vec3d target_{};
    bool hasTarget_ = false;
    // Java velocity vector (blocks/tick) — integrated with the same
    // thrust/drag model as EnderDragonEntity.tickMovement so flight
    // speeds match vanilla (cruise, strafe, charge, landing).
    Math::Vec3d velocity_{};
    // Java field_20865: yaw steering momentum, persists across phases.
    float yawMomentum_ = 0.0f;

    // Orbit flip flags (Java field_7044 holding / field_7058 strafe).
    bool orbitFlipHolding_ = false;
    bool orbitFlipStrafe_ = false;

    // STRAFE_PLAYER state.
    bool strafeHasPlayer_ = false;
    Math::Vec3d strafePlayerPos_{};
    int strafeLockTicks_ = 0;   // field_7060 fireball aim counter
    bool strafeOverheadMode_ = false;

    // CHARGING_PLAYER state.
    bool chargeHasTarget_ = false;
    Math::Vec3d chargeTarget_{};
    int chargeStuckTicks_ = 0;
    int chargeHitCooldown_ = 0;

    // LANDING / DYING cached targets.
    bool landingTargetValid_ = false;
    Math::Vec3d landingTarget_{};
    bool dyingTargetValid_ = false;
    Math::Vec3d dyingTarget_{};
    // Stall detection: Java's move() collision kills the dragon when its
    // dive clips terrain/the fountain; our collision-free setPosition can
    // settle into a stable orbit where neither distance check nor block
    // contact ever fires. Track the closest approach and kill when the
    // dragon stops making progress — same outcome, ~10s instead of the
    // 600-tick timeout.
    double dyingBestD2_ = -1.0;
    int dyingStallTicks_ = 0;

    // TAKEOFF first-tick flag (Java field_7056).
    bool takeoffFirstTick_ = true;

    // SITTING_* shared counters (Java per-phase ticks + field_7052).
    int sittingTicks_ = 0;
    int flameCount_ = 0;
    int flameCloudId_ = -1;

    // HOVER cached position.
    bool hoverTargetValid_ = false;
    Math::Vec3d hoverTarget_{};

    // Java field_7029: damage accumulated while sitting; >25% max health
    // forces TAKEOFF.
    float sittingDamageAccum_ = 0.0f;

    // Java method_6825/6827: contact damage aura — entities the flying
    // dragon's body sweeps through take 5 damage (skipped while sitting).
    int pushDamageCooldown_ = 0;

    // Crystal heal link (moved from IntegratedServer's DragonFightState).
    std::int32_t crystalId_ = -1;
    int crystalScan_ = 0;
    int healTicks_ = 0;
};

} // namespace server
