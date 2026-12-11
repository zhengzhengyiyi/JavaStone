#pragma once

#include "entity/PassiveAnimalEntity.h"

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace entity {

/**
 * HorseEntity — Java's net.minecraft.entity.passive.HorseEntity and the
 * rest of the AbstractHorseEntity family (donkey, mule, llama,
 * trader_llama, skeleton_horse, zombie_horse).
 *
 * A rideable passive animal: Java HorseBaseEntity keeps a two-slot
 * inventory — slot 0 the saddle, slot 1 the armor — and exposes
 * isSaddled()/canBeSaddled(). A saddled horse boards like a boat through
 * the shared vehicle path (VehicleMoveC2SPacket stays client-authoritative
 * for prediction, like Java's ridden entity).
 *
 * The visual variant rides the EntityVariantS2CPacket channel as
 * "<variantInt>/<saddled>/<armorItemId>":
 *  - variantInt is Java HorseEntity.VARIANT — (color % 7) | ((markings % 5) << 8)
 *    selecting horse_<color>.png + horse_markings_<marking>.png layers.
 *    Donkey/mule/llama/skeleton/zombie horses ignore the colour bits and
 *    use their fixed (or llama-colour) textures.
 *  - saddled is 0/1 (Java HorseBaseEntity.SADDLED tracked data).
 *  - armorItemId is the equipped *_horse_armor item id, 0 = none
 *    (Java EquipmentSlot.CHEST stack).
 */
class HorseEntity final : public PassiveAnimalEntity {
public:
    HorseEntity(int typeId, std::int32_t id, double x, double y, double z);

    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

    // Java Entity passengers (single rider for horses).
    void addPassenger(std::int32_t entityId);
    void removePassenger(std::int32_t entityId);
    bool hasPassengers() const { return !passengerIds_.empty(); }
    bool hasPassenger(std::int32_t entityId) const;
    std::int32_t getPrimaryPassenger() const {
        return passengerIds_.empty() ? -1 : passengerIds_.front();
    }
    const std::vector<std::int32_t>& getPassengerIds() const {
        return passengerIds_;
    }
    // Java Entity.updatePassengerPosition for a single rider: the player
    // stands on the saddle ~80% of body height up.
    void getSeatPosition(double& x, double& y, double& z) const;

    // Java HorseBaseEntity.isSaddled/canBeSaddled + HorseEntity armor.
    bool canBeSaddled() const { return true; }
    bool isSaddled() const { return saddled_; }
    void setSaddled(bool saddled);
    // Equipped horse-armor item id (0 = none). Java stores the ItemStack;
    // we keep the registry id — the variant string carries it to clients.
    int getArmorItemId() const { return armorItemId_; }
    void setArmorItemId(int itemId);
    // Java HorseEntity.VARIANT packed int (colour | markings<<8) — the
    // renderer maps it to the layered texture spec.
    int getVariantInt() const { return variantInt_; }

    // Parses "<variantInt>/<saddled>/<armorItemId>"; missing fields keep
    // their current values so partial strings stay valid.
    void parseVariantFields();
    // Rebuilds the variant_ string from the fields and stores it — the
    // caller is responsible for sending EntityVariantS2CPacket.
    void syncVariantString();

    // Java HorseEntity VARIANT roll: colour in [0,7), markings in [0,5).
    static int rollVariantInt(std::mt19937& random);

    // Rider controls. The server stores the latest PlayerInputC2SPacket
    // values; the client drives prediction with the same setters.
    // sideways: +1 = turn right (Java moveStrafing sign), forward: +1
    // = forward, jumping: space held.
    void setRiderInput(float sideways, float forward, bool jumping);

protected:
    void tickAi(const ai::AiContext& context) override;

private:
    void faceYaw(float yaw);

    std::vector<std::int32_t> passengerIds_;
    bool saddled_ = false;
    int armorItemId_ = 0;
    int variantInt_ = 0;
    float riderSideways_ = 0.0f;
    float riderForward_ = 0.0f;
    bool riderJumping_ = false;
};

} // namespace entity
