#pragma once

#include "entity/LivingEntity.h"
#include "util/math/Box.h"

#include <functional>
#include <vector>

namespace entity {

enum class PassiveAnimalKind {
    COW,
    SHEEP,
    PIG
};

struct PassiveAnimalSpawn {
    std::int32_t entityId = 0;
    PassiveAnimalKind kind = PassiveAnimalKind::COW;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

std::vector<PassiveAnimalSpawn> generatePassiveAnimalSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks);

class PassiveAnimalEntity final : public ::LivingEntity {
public:
    PassiveAnimalEntity(PassiveAnimalKind kind, std::int32_t id, double x, double y, double z);

    void tick() override;
    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides);
    PassiveAnimalKind getKind() const { return kind_; }
    Math::Box getBoundingBox() const;
    bool damage(float amount);
    void applyKnockback(double impulseX, double strength, double impulseZ);
    void applyServerHit(float health, bool dead, double x, double y, double z,
                        double velocityX, double velocityY, double velocityZ);
    bool isDead() const { return dead_; }
    bool isHurt() const { return hurtTime_ > 0; }
    double getVelocityX() const { return velocityX_; }
    double getVelocityY() const { return velocityY_; }
    double getVelocityZ() const { return velocityZ_; }

private:
    void dropLoot();

    PassiveAnimalKind kind_;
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
};

} // namespace entity