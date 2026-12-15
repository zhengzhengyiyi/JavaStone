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
    // Enchantment payload (Java PersistentProjectileEntity fields):
    // punch knockback level, ignite-on-hit ticks, extra damage vs
    // aquatic victims (impaling), and the stack a thrown trident
    // carries back to its owner on despawn.
    void setEnchantData(int punch, int igniteTicks,
                        const float groupBonus[4], int loyaltyLevel,
                        const inventory::ItemStack& ret, bool hasReturn) {
        punch_ = punch; igniteTicks_ = igniteTicks;
        for (int i = 0; i < 4; ++i) groupBonus_[i] = groupBonus[i];
        loyaltyLevel_ = loyaltyLevel;
        returnItem_ = ret; hasReturnItem_ = hasReturn;
    }

    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

private:
    double velX_ = 0.0, velY_ = 0.0, velZ_ = 0.0;
    float damage_ = 2.0f;
    int effectId_ = -1, effectAmplifier_ = 0, effectDurationTicks_ = 0;
    std::int32_t ownerId_ = -1;
    int punch_ = 0, igniteTicks_ = 0, loyaltyLevel_ = 0;
    float groupBonus_[4] = {};
    inventory::ItemStack returnItem_;
    bool hasReturnItem_ = false;
    int ageTicks_ = 0;
    int stuckTicks_ = -1;   // >=0 while lodged in a block

    // Java PersistentProjectileEntity despawn: a carried trident stack
    // returns to its owner (loyalty -> inventory, else world drop).
    void returnCarriedItem(const ai::AiContext& context) {
        if (!hasReturnItem_ || !context.returnProjectileItem) return;
        hasReturnItem_ = false;
        context.returnProjectileItem(ownerId_, returnItem_, loyaltyLevel_,
                                     x_, y_, z_);
    }
};

} // namespace entity
