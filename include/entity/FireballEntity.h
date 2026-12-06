#pragma once

#include "entity/PassiveAnimalEntity.h"

namespace entity {

/**
 * FireballEntity — Java's small fireball projectile (blaze attack).
 * Flies straight along its launch velocity, damages the player on
 * contact, and pops on block impact or after its lifetime expires.
 */
class FireballEntity final : public PassiveAnimalEntity {
public:
    FireballEntity(int typeId, std::int32_t id, double x, double y, double z);

    // velocity is in blocks-per-tick, already scaled by the shooter.
    void launch(double vx, double vy, double vz) { velX_ = vx; velY_ = vy; velZ_ = vz; }

    // Java DragonFireballEntity.onEntityHit additionally leaves a
    // lingering dragon-breath cloud at the impact point. The server
    // sets this for dragon_fireball shots; args are impact x,y,z.
    std::function<void(double, double, double)> onImpact;

    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

private:
    bool impact(const ai::AiContext& context, double x, double y, double z);

    double velX_ = 0.0;
    double velY_ = 0.0;
    double velZ_ = 0.0;
    int ageTicks_ = 0;
};

} // namespace entity
