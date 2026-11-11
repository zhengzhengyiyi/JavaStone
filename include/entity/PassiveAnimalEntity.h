#pragma once

#include "entity/LivingEntity.h"
#include "entity/ai/AiContext.h"
#include "entity/ai/goal/GoalSelector.h"
#include "util/math/Box.h"
#include "world/Dimension.h"

#include <functional>
#include <random>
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
};

std::vector<PassiveAnimalSpawn> generatePassiveAnimalSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks);

// Nether monster spawning (Java NetherBiome MONSTER entries: zombie
// pigman weight 100, ghast weight 50). Scans for netherrack surface
// columns in the chunk's 16x128 block volume.
std::vector<PassiveAnimalSpawn> generateNetherMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks);

class PassiveAnimalEntity final : public ::LivingEntity {
public:
    PassiveAnimalEntity(int typeId, std::int32_t id, double x, double y, double z);

    void tick() override;
    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {});
    int getTypeId() const { return typeId_; }
    const EntityTypeDefinition* getType() const;
    PassiveAnimalKind getKind() const;
    bool isFlying() const;
    // Dimension the entity lives in (server assigns at spawn; the client
    // only ever holds entities of its current dimension).
    ::world::Dimension getDimension() const { return dimension_; }
    void setDimension(::world::Dimension dimension) { dimension_ = dimension; }
    Math::Box getBoundingBox() const;
    bool damage(float amount);
    void applyKnockback(double impulseX, double strength, double impulseZ);
    void applyServerHit(float health, bool dead, double x, double y, double z,
                        double velocityX, double velocityY, double velocityZ);
    bool isDead() const { return dead_; }
    bool isHurt() const { return hurtTime_ > 0; }
    bool isOnGround() const { return onGround_; }
    double getVelocityX() const { return velocityX_; }
    double getVelocityY() const { return velocityY_; }
    double getVelocityZ() const { return velocityZ_; }

    // AI hooks (mirrors MobEntityWithAi navigation/look controls).
    std::mt19937& getRandom() { return random_; }
    float nextFloat() { return floatDist_(random_); }
    int nextInt(int bound);
    void setSteerVelocity(double x, double z) { steerX_ = x; steerZ_ = z; }
    double getSteerX() const { return steerX_; }
    double getSteerZ() const { return steerZ_; }
    void requestJump() { jumpRequested_ = true; }
    int getFleeTime() const { return fleeTime_; }
    void getFleeDirection(double& x, double& z) const { x = fleeDirX_; z = fleeDirZ_; }
    void onEatingGrass() { eatingGrassTimer_ = 40; }
    int getEatingGrassTimer() const { return eatingGrassTimer_; }

    // Walk-cycle animation state, advanced once per tick from actual movement.
    void updateWalkAnimation();
    float getWalkPhase() const { return walkPhase_; }
    float getWalkSwing() const { return walkSwing_; }
    // Decrements timed state (hurt flash, flee, eating) without running AI or
    // physics; used when the server drives movement and local prediction is off.
    void tickStatusEffects();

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
    bool onGround_ = true;
    bool dead_ = false;
    bool lootDropHandled_ = false;

    ai::GoalSelector goalSelector_;
    std::mt19937 random_;
    std::uniform_real_distribution<float> floatDist_{0.0f, 1.0f};
    double steerX_ = 0.0;
    double steerZ_ = 0.0;
    bool jumpRequested_ = false;
    int fleeTime_ = 0;
    double fleeDirX_ = 0.0;
    double fleeDirZ_ = 0.0;
    int eatingGrassTimer_ = 0;

    float walkPhase_ = 0.0f;
    float walkSwing_ = 0.0f;
    double lastAnimX_ = 0.0;
    double lastAnimZ_ = 0.0;
};

} // namespace entity
