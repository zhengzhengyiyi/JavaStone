#pragma once

#include "entity/PassiveAnimalEntity.h"

namespace entity {

/**
 * ArrowEntity — Java's arrow projectile (skeleton/stray/pillager
 * shots). Flies straight with light gravity + drag, damages the player
 * on contact, sticks in blocks briefly, then despawns.
 */
class ArrowEntity final : public PassiveAnimalEntity {
public:
    ArrowEntity(int typeId, std::int32_t id, double x, double y, double z);

    void launch(double vx, double vy, double vz) {
        velX_ = vx; velY_ = vy; velZ_ = vz;
    }
    void setShot(float damage, int effectId, int effectAmplifier,
                 int effectDurationTicks, std::int32_t ownerId) {
        damage_ = damage; effectId_ = effectId;
        effectAmplifier_ = effectAmplifier;
        effectDurationTicks_ = effectDurationTicks; ownerId_ = ownerId;
    }

    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

private:
    double velX_ = 0.0, velY_ = 0.0, velZ_ = 0.0;
    float damage_ = 2.0f;
    int effectId_ = -1, effectAmplifier_ = 0, effectDurationTicks_ = 0;
    std::int32_t ownerId_ = -1;
    int ageTicks_ = 0;
    int stuckTicks_ = -1;   // >=0 while lodged in a block
};

} // namespace entity
