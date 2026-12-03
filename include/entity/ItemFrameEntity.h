#pragma once

#include "entity/PassiveAnimalEntity.h"

namespace entity {

/**
 * ItemFrameEntity — Java's net.minecraft.entity.decoration.ItemFrameEntity.
 *
 * A stationary wall/floor/ceiling decoration: no AI, no physics, no despawn.
 * `facing_` uses Java's Direction ids (0=down 1=up 2=north 3=south 4=west
 * 5=east) — the direction the frame faces, i.e. away from the supporting
 * block. `attachmentPos` is the cell the frame occupies (one block in front
 * of the supporting block), recovered from the spawn position like Java's
 * method_6895: pos = attachmentCenter - facing * 0.46875.
 *
 * The held stack arrives via EntityTrackerUpdate (tracked data ids 7 =
 * ITEM_STACK, 8 = ROTATION — see ItemFrameEntity.initDataTracker).
 */
class ItemFrameEntity final : public PassiveAnimalEntity {
public:
    ItemFrameEntity(int typeId, std::int32_t id, double x, double y, double z);

    // No AI, no physics — Java ItemFrameEntity is a pure decoration.
    void tick() override;
    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

    // Java Direction id of the face the frame shows (2=north 3=south
    // 4=west 5=east for wall frames; 0=down 1=up for floor/ceiling).
    int getFacing() const { return facing_; }
    void setFacing(int directionId);
    // Recovered from the EntitySpawn yaw/pitch bytes: horizontal facings
    // encode yaw = horizontalIndex * 90, vertical facings pitch = -+90.
    void setFacingFromAngles(float yawDegrees, float pitchDegrees);

    // attachmentPos — the block cell containing the frame.
    int getAttachmentX() const { return attachX_; }
    int getAttachmentY() const { return attachY_; }
    int getAttachmentZ() const { return attachZ_; }

    // Held item (tracked data ITEM_STACK). mapId mirrors ItemStack::mapId
    // for filled_map (-1 = none).
    bool hasItem() const { return hasItem_; }
    int getHeldItemId() const { return heldItemId_; }
    int getHeldCount() const { return heldCount_; }
    int getHeldMapId() const { return heldMapId_; }
    void setHeldItem(int itemId, int count, int mapId);
    void clearHeldItem() { hasItem_ = false; heldItemId_ = 0; heldCount_ = 0; heldMapId_ = -1; }

    // Java ROTATION tracked data: item spin in 45° steps (0-7); maps use
    // only rotation % 4 (90° steps) like ItemFrameEntityRenderer.
    int getRotation() const { return rotation_; }
    void setRotation(int rotation) { rotation_ = rotation % 8; }

private:
    void recomputeAttachmentPos();

    int facing_ = 3; // SOUTH
    int attachX_ = 0;
    int attachY_ = 0;
    int attachZ_ = 0;
    bool hasItem_ = false;
    int heldItemId_ = 0;
    int heldCount_ = 0;
    int heldMapId_ = -1;
    int rotation_ = 0;
};

} // namespace entity
