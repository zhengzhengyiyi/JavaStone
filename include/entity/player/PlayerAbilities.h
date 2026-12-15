#pragma once

#include <memory>
#include <string>

namespace nbt {
class CompoundTag;
}

namespace entity::player {

/**
 * Java net.minecraft.entity.player.PlayerAbilities: the per-player
 * capability flags (invulnerable/flying/allowFlying/creativeMode/
 * allowModifyWorld) plus walk/fly speed. GameMode.setAbilities() derives
 * the flags from the gamemode; serialize()/deserialize() persist them in
 * player NBT under the "abilities" compound.
 */
class PlayerAbilities {
public:
    bool invulnerable = false;
    bool flying = false;
    bool allowFlying = false;
    bool creativeMode = false;
    bool allowModifyWorld = true;

    float getFlySpeed() const { return flySpeed_; }
    void setFlySpeed(float flySpeed) { flySpeed_ = flySpeed; }
    float getWalkSpeed() const { return walkSpeed_; }
    void setWalkSpeed(float walkSpeed) { walkSpeed_ = walkSpeed; }

    // Java PlayerAbilities.serialize — writes the "abilities" compound
    // into the player tag.
    void serialize(nbt::CompoundTag& tag) const;
    // Java PlayerAbilities.deserialize — reads the "abilities" compound.
    void deserialize(const nbt::CompoundTag& tag);

private:
    float flySpeed_ = 0.05f;
    float walkSpeed_ = 0.1f;
};

} // namespace entity::player
