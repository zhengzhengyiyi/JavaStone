#include "entity/ItemFrameEntity.h"

#include <cmath>

namespace entity {

namespace {

// Java Direction unit vectors by direction id.
// 0=down 1=up 2=north 3=south 4=west 5=east
constexpr float kDirX[6] = {0, 0, 0, 0, -1, 1};
constexpr float kDirY[6] = {-1, 1, 0, 0, 0, 0};
constexpr float kDirZ[6] = {0, 0, -1, 1, 0, 0};

float normalizeDegrees(float degrees) {
    float d = std::fmod(degrees, 360.0f);
    if (d < 0.0f) d += 360.0f;
    return d;
}

} // namespace

ItemFrameEntity::ItemFrameEntity(int typeId, std::int32_t id,
                                 double x, double y, double z)
    : PassiveAnimalEntity(typeId, id, x, y, z) {}

void ItemFrameEntity::tick() {
    tickStatusEffects();
}

void ItemFrameEntity::tickWithCollision(
    const std::function<bool(const Math::Box&)>& /*collides*/,
    const ai::AiContext& /*context*/) {
    tickStatusEffects();
}

void ItemFrameEntity::setFacing(int directionId) {
    if (directionId < 0 || directionId > 5) directionId = 3;
    facing_ = directionId;
    recomputeAttachmentPos();
}

void ItemFrameEntity::setFacingFromAngles(float yawDegrees, float pitchDegrees) {
    const float yaw = normalizeDegrees(yawDegrees);
    float pitch = normalizeDegrees(pitchDegrees);
    if (pitch > 180.0f) pitch -= 360.0f; // signed pitch in (-180, 180]
    if (std::fabs(pitch) > 45.0f) {
        // Vertical facing: Java pitch = -90*direction.offset, so
        // pitch=-90 => facing UP (1), pitch=+90 => DOWN (0).
        facing_ = pitch < 0.0f ? 1 : 0;
    } else {
        // yaw = facing.getHorizontal() * 90 with horizontal order
        // south=0, west=1, north=2, east=3 -> Java ids 3,4,2,5.
        static const int kHorizontalFacing[4] = {3, 4, 2, 5};
        const int h = static_cast<int>(std::lround(yaw / 90.0f)) & 3;
        facing_ = kHorizontalFacing[h];
    }
    recomputeAttachmentPos();
}

void ItemFrameEntity::recomputeAttachmentPos() {
    // EntitySpawnS2CPacket for decoration entities sends
    // getDecorationBlockPos() — the attachment cell itself — as x/y/z
    // (EntitySpawnS2CPacket(entity, type, facing, pos)), not the entity's
    // interpolated position. The spawn pos IS attachmentPos.
    attachX_ = static_cast<int>(std::floor(getX()));
    attachY_ = static_cast<int>(std::floor(getY()));
    attachZ_ = static_cast<int>(std::floor(getZ()));
    // Java method_6895: entity pos = attachmentCenter - facing*0.46875.
    setPosition(attachX_ + 0.5 - kDirX[facing_] * 0.46875,
                attachY_ + 0.5 - kDirY[facing_] * 0.46875,
                attachZ_ + 0.5 - kDirZ[facing_] * 0.46875);
}

void ItemFrameEntity::setHeldItem(int itemId, int count, int mapId) {
    heldItemId_ = itemId;
    heldCount_ = count;
    heldMapId_ = mapId;
    hasItem_ = itemId > 0 && count > 0;
}

} // namespace entity
