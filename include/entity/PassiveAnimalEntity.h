#pragma once

#include "entity/LivingEntity.h"
#include "entity/ai/AiContext.h"
#include "entity/ai/goal/GoalSelector.h"
#include "effect/StatusEffect.h"
#include "util/math/Box.h"
#include "world/Dimension.h"

#include <array>
#include <chrono>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace entity {

struct EntityTypeDefinition;

enum class PassiveAnimalKind {
    COW,
    SHEEP,
    PIG
};

struct PassiveAnimalSpawn {
    std::int32_t entityId = 0;
    // EntityTypes registry raw id — arbitrary types, not just the legacy
    // PassiveAnimalKind enum.
    int typeId = 0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    // Java SlimeEntity.size (1-4): scales hitbox/health for slime and
    // magma_cube. 0 = use the type's registered dimensions.
    int mobSize = 0;
    // Optional EntityVariantS2CPacket payload sent right after spawn
    // (slime size for model selection). Empty = no variant packet.
    std::string variant;
};

std::vector<PassiveAnimalSpawn> generatePassiveAnimalSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks,
    const std::vector<std::uint8_t>* chunkBiomes = nullptr);

// Nether monster spawning (Java Nether Wastes weights for ghasts,
// zombified piglins, and piglins). Scans for netherrack surface columns
// in the chunk's 16x256 block volume.
std::vector<PassiveAnimalSpawn> generateNetherMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks,
    const std::vector<std::uint8_t>* chunkBiomes = nullptr);

// Overworld monsters are spawned dynamically by IntegratedServer's
// trySpawnOverworldHostiles (Java SpawnHelper equivalent) — light-level
// and time-of-day checks can't be baked into chunk generation.

// Java ChunkGenerator.isSlimeChunk hash — shared by the chunk-gen spawn
// table and the dynamic hostile spawner.
bool isSlimeChunk(std::int64_t seed, int chunkX, int chunkZ);

// End spawning (Java EndBiome MONSTER entries: enderman). Scans for
// end_stone surface columns in the chunk's 16x256 block volume.
std::vector<PassiveAnimalSpawn> generateEndMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks);

// Village spawning (Java VillageSiege/villager POI spawns, simplified):
// chunks within ~2 chunks of a village structure start get 1-2 villagers;
// chunks near the centre may also spawn an iron golem. The caller must
// verify the chunk sits in a village-capable biome first.
std::vector<PassiveAnimalSpawn> generateVillageSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks);

class PassiveAnimalEntity : public ::LivingEntity {
public:
    PassiveAnimalEntity(int typeId, std::int32_t id, double x, double y, double z);

    void tick() override;
    virtual void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {});
    int getTypeId() const { return typeId_; }
    const EntityTypeDefinition* getType() const;
    // Java EntityAttributes.GENERIC_MOVEMENT_SPEED. 0 means "not set" —
    // goals then fall back to their legacy SPEED_SCALE tuning.
    double movementSpeedAttribute() const { return movementSpeedAttribute_; }
    void setMovementSpeedAttribute(double value) {
        movementSpeedAttribute_ = value;
    }
    // Converts a Java navigation speed (the `speed` argument goals pass
    // to MoveControl, ~1.0 for most mobs) into this port's per-tick steer
    // magnitude. Java: MoveControl sets movementSpeed = navSpeed * attr,
    // travel accel = (navSpeed*attr)^2, friction 0.546 -> terminal
    // (navSpeed*attr)^2/0.454 blocks/tick. This port merges steer then
    // applies 0.6 momentum + 0.546 friction -> terminal steer/0.6724,
    // so steer = (navSpeed*attr)^2 * 0.6724/0.454 = *1.481.
    // legacyScale preserves each goal's old speed*SPEED_SCALE behavior
    // for entities without an attribute (passive mobs).
    double goalSteerSpeed(double navSpeed, double legacyScale) const {
        if (movementSpeedAttribute_ > 0.0) {
            const double s = navSpeed * movementSpeedAttribute_;
            return s * s * 1.481;
        }
        return navSpeed * legacyScale;
    }
    PassiveAnimalKind getKind() const;
    bool isFlying() const;
    // Dimension the entity lives in (server assigns at spawn; the client
    // only ever holds entities of its current dimension).
    ::world::Dimension getDimension() const { return dimension_; }
    void setDimension(::world::Dimension dimension) { dimension_ = dimension; }
    Math::Box getBoundingBox() const;
    virtual bool damage(float amount);
    // DamageSource-aware variant: explosiveSource=true marks hits from
    // Explosion (Java DamageSource.isExplosive) — EndCrystalEntity uses
    // it to skip its death blast when another explosion did the kill.
    // Defaults to plain damage() for every other entity.
    virtual bool damageEx(float amount, bool explosiveSource) {
        (void)explosiveSource;
        return damage(amount);
    }
    void applyKnockback(double impulseX, double strength, double impulseZ);
    void applyServerHit(float health, bool dead, double x, double y, double z,
                        double velocityX, double velocityY, double velocityZ);
    bool isDead() const { return dead_; }
    bool isHurt() const { return hurtTime_ > 0; }
    // Java LivingEntity.handleStatus hurt events (EntityStatusS2CPacket):
    // sets the red-flash timer without touching health.
    void triggerHurtFlash() { if (!dead_) hurtTime_ = 10; }
    // Java Entity.setOnFireFor: burnTicks_ remaining; fire deals 1 damage
    // per second while burning (fire aspect sets this on hit). Types
    // registered makeFireImmune in Java never ignite.
    void setBurnTicks(int ticks) { if (!dead_ && !isFireImmune()) burnTicks_ = ticks; }
    // Java EntityType.isFireImmune (makeFireImmune registrations).
    bool isFireImmune() const;
    int getBurnTicks() const { return burnTicks_; }
    // Client-side copies render fire but must not take burn damage —
    // health/death stay server-authoritative.
    void setBurnDamageEnabled(bool enabled) { burnDamageEnabled_ = enabled; }
    bool isOnFire() const { return burnTicks_ > 0; }
    bool isOnGround() const { return onGround_; }
    double getHeight() const { return height_; }
    // Vehicle subclasses (BoatEntity) run their own collision integration
    // and report ground contact through this.
    void setOnGroundFlag(bool onGround) { onGround_ = onGround; }
    double getVelocityX() const { return velocityX_; }
    double getVelocityY() const { return velocityY_; }
    double getVelocityZ() const { return velocityZ_; }
    // Server-authoritative velocity (Java EntityVelocityUpdateS2CPacket).
    void setVelocity(double x, double y, double z) {
        velocityX_ = x;
        velocityY_ = y;
        velocityZ_ = z;
    }

    // AI hooks (mirrors MobEntityWithAi navigation/look controls).
    std::mt19937& getRandom() { return random_; }
    float nextFloat() { return floatDist_(random_); }
    int nextInt(int bound);
    void setSteerVelocity(double x, double z) { setSteerVelocity(x, 0.0, z); }
    // 3-axis steer for flying mobs (blaze hover); y is ignored on ground.
    void setSteerVelocity(double x, double y, double z) {
        steerX_ = x; steerY_ = y; steerZ_ = z;
    }
    double getSteerY() const { return steerY_; }
    // Zeroes physics velocity and AI steer — used when teleporting.
    // Clears onGround_ too: the destination's support is unknown, so the
    // next tick must re-evaluate gravity instead of hovering on a stale
    // ground flag while velocity sits at exactly zero.
    void resetMotion() {
        velocityX_ = velocityY_ = velocityZ_ = 0.0;
        steerX_ = steerY_ = steerZ_ = 0.0;
        onGround_ = false;
    }
    double getSteerX() const { return steerX_; }
    double getSteerZ() const { return steerZ_; }
    // Java SwimGoal channel: vertical swim input that survives the
    // per-tick steer reset and never fights MOVE-control goals.
    void setSwimSteerY(double y) { swimSteerY_ = y; }
    bool isInWater() const { return inWater_; }
    void requestJump() { jumpRequested_ = true; }
    int getFleeTime() const { return fleeTime_; }
    void getFleeDirection(double& x, double& z) const { x = fleeDirX_; z = fleeDirZ_; }
    void onEatingGrass() { eatingGrassTimer_ = 40; }
    int getEatingGrassTimer() const { return eatingGrassTimer_; }

    // Variant driven by EntityVariantS2CPacket — used for villager skins,
    // Piglin weapon loadouts, and other visual entity state.
    void setVariant(const std::string& variant);
    const std::string& getVariant() const { return variant_; }
    std::string piglinWeaponVariant() const;
    bool isPiglinAdmiring() const;
    bool isPiglinCelebrating() const;
    void startPiglinAdmiring();
    void stopPiglinAdmiring();
    void startPiglinCelebrating();
    void stopPiglinCelebrating();

    // Java MobEntity.attack damage/effect plumbing for hostile AI.
    // mobSize scales the hitbox for slime/magma_cube (Java
    // SlimeEntity.setSize); harmless for other types.
    void setMobSize(int size);
    int getMobSize() const { return mobSize_; }
    // Spider/cave-spider wall climbing (Java SpiderEntity.climbing):
    // while set, horizontal collisions climb instead of stopping.
    void setClimbing(bool climbing) { climbing_ = climbing; }
    bool isClimbing() const { return climbing_; }
    // Variable-power jump for slime hops (Java jumpStrength).
    void requestJumpPower(double power) {
        jumpRequested_ = true;
        jumpPower_ = power;
    }
    // Java LivingEntity.addStatusEffect on mobs — poison/wither DoT,
    // slowness etc. Ticked down in tickStatusEffects; damage applies
    // only where burnDamageEnabled_ (server-authoritative side).
    // addStatusEffect semantics: false when the existing entry is not
    // weaker (Java canApplyStatusEffect); instant effects return false
    // like Java's non-persistent path on this simplified model.
    bool applyMobEffect(::effect::Id id, int amplifier, int durationTicks);
    // Java LivingEntity.removeStatusEffect / clearStatusEffects.
    bool removeMobEffect(::effect::Id id);
    bool clearMobEffects();
    bool hasMobEffect(::effect::Id id) const;
    const std::vector<::effect::ActiveEffect>& getMobEffects() const {
        return mobEffects_;
    }

    // Walk-cycle animation state, advanced once per tick from actual movement.
    void updateWalkAnimation();
    // Server-driven variant: the caller supplies the authoritative
    // per-tick displacement (smoothed) so network easing jitter doesn't
    // read as limb swing. speed is blocks-per-tick.
    void updateWalkAnimationNet(float speed);
    // Ender-dragon visual sampling (flap phase + yaw/y history ring).
    // Runs for both local and server-driven dragons — server-owned
    // animals skip updateWalkAnimation, so without this the dragon's
    // body segments freeze and the model looks like it teleports.
    // speed is blocks-per-tick (used only for the sitting heuristic).
    void updateDragonAnimation(float speed);
    float getWalkPhase() const { return walkPhase_; }
    float getWalkSwing() const { return walkSwing_; }

    // Entity emote (EntityEmoteS2CPacket): "no" triggers Java's
    // sayNo() — a 40-tick head roll rendered via the model's emote
    // channel. getEmoteSeconds() returns elapsed emote time or <0.
    void triggerEmote(const std::string& emote);
    float getEmoteSeconds() const;
    // Java CreeperEntity fuse progress (0..~1.07) driving the swell
    // animation. The server stores the authoritative value and ships it
    // in EntityPositionS2CPacket; the client eases swellDisplay_ toward
    // it per rendered frame so the inflate doesn't step at tick rate.
    void setSwellProgress(float progress) { swellProgress_ = progress; }
    float getSwellProgress() const { return swellProgress_; }
    float swellForRender();
    // Decrements timed state (hurt flash, flee, eating) without running AI or
    // physics; used when the server drives movement and local prediction is off.
    void tickStatusEffects();

    // Ender dragon animation state — mirrors Java EnderDragonEntity's
    // field_7026 (64-entry ring of past (yaw, y) samples, one per tick)
    // and field_7030 (flap phase accumulator). Only meaningful for
    // minecraft:ender_dragon; updated inside updateWalkAnimation.
    struct DragonHistorySample { double yaw = 0.0; double y = 0.0; };
    const std::array<DragonHistorySample, 64>& dragonHistory() const { return dragonHistory_; }
    int dragonHistoryIndex() const { return dragonHistoryIndex_; }
    float dragonFlapPhase() const { return dragonFlap_; }
    float dragonPrevFlapPhase() const { return dragonPrevFlap_; }
    bool dragonSitting() const { return dragonSitting_; }
    void setDragonSitting(bool sitting) { dragonSitting_ = sitting; }
    // Java method_6817: interpolated (yaw, y) i ticks back. alpha is the
    // fraction toward the newest sample (1.0 = latest).
    void dragonPosAt(int index, float alpha, double& yaw, double& y) const;

    // Entity age in ticks — Java EnderCrystalEntity.field_7034: starts
    // at a random 0..99999 phase and increments once per entity tick.
    // Tick-driven rather than wall-clock so animations freeze while the
    // game is paused. getAgeTicks() adds the fraction toward the next
    // tick for smooth rendering (clamped, so a paused clock holds still).
    void tickAge();
    float getAgeTicks() const;

protected:
    // AI tick hook — HorseEntity swaps in rider controls while mounted.
    // Default runs the goal selector.
    virtual void tickAi(const ai::AiContext& context);

private:
    void dropLoot();
    void initGoals();

    int typeId_ = 0;
    ::world::Dimension dimension_ = ::world::Dimension::Overworld;
    double width_;
    double height_;
    double groundY_ = 0.0;
    double velocityX_ = 0.0;
    double velocityY_ = 0.0;
    double velocityZ_ = 0.0;
    int hurtTime_ = 0;
    int burnTicks_ = 0;
    int burnDamageClock_ = 0;
    int mobEffectClock_ = 0;
    int mobEffectClock2_ = 0;
    bool burnDamageEnabled_ = true;
    bool onGround_ = true;
    bool dead_ = false;
    bool lootDropHandled_ = false;
    float swellProgress_ = 0.0f;   // authoritative fuse progress (server)
    float swellDisplay_ = 0.0f;    // frame-eased copy for the renderer

    ai::GoalSelector goalSelector_;
    std::mt19937 random_;
    std::uniform_real_distribution<float> floatDist_{0.0f, 1.0f};
    double steerX_ = 0.0;
    double steerY_ = 0.0;
    double steerZ_ = 0.0;
    double swimSteerY_ = 0.0;
    double movementSpeedAttribute_ = 0.0;
    bool jumpRequested_ = false;
    double jumpPower_ = -1.0;   // -1 = default 0.42 jump
    bool climbing_ = false;
    int mobSize_ = 1;
    double baseWidth_ = 0.6;
    double baseHeight_ = 1.95;
    float baseMaxHealth_ = 10.0f;
    bool inWater_ = false;
    std::vector<::effect::ActiveEffect> mobEffects_;
    int fleeTime_ = 0;
    double fleeDirX_ = 0.0;
    double fleeDirZ_ = 0.0;
    int eatingGrassTimer_ = 0;

    float walkPhase_ = 0.0f;
    float walkSwing_ = 0.0f;
    double lastAnimX_ = 0.0;
    double lastAnimZ_ = 0.0;

    std::string emote_;
    std::chrono::steady_clock::time_point emoteStart_{};

    std::array<DragonHistorySample, 64> dragonHistory_{};
    int dragonHistoryIndex_ = -1;
    float dragonPrevFlap_ = 0.0f;
    float dragonFlap_ = 0.0f;
    bool dragonSitting_ = false;
    std::chrono::steady_clock::time_point dragonLastSample_{};
    int ageTicks_ = -1;   // lazy: random phase on first tickAge()
    std::chrono::steady_clock::time_point lastAgeTick_{};
    std::string variant_;
    int piglinAdmireTicks_ = 0;
    int piglinCelebrateTicks_ = 0;
    int piglinHuntCooldownTicks_ = 1200;
    int piglinHuntAttackCooldownTicks_ = 0;
};

} // namespace entity
