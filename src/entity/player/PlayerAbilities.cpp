#include "entity/player/PlayerAbilities.h"

#include "nbt/CompoundTag.h"
#include "nbt/Tags.h"

namespace entity::player {

void PlayerAbilities::serialize(nbt::CompoundTag& tag) const {
    auto abilities = std::make_shared<nbt::CompoundTag>();
    abilities->putBoolean("invulnerable", invulnerable);
    abilities->putBoolean("flying", flying);
    abilities->putBoolean("mayfly", allowFlying);
    abilities->putBoolean("instabuild", creativeMode);
    abilities->putBoolean("mayBuild", allowModifyWorld);
    abilities->putFloat("flySpeed", flySpeed_);
    abilities->putFloat("walkSpeed", walkSpeed_);
    tag.putCompound("abilities", abilities);
}

void PlayerAbilities::deserialize(const nbt::CompoundTag& tag) {
    // Java: tag.contains("abilities", 10) — compound type check.
    if (!tag.contains("abilities", 10)) return;
    const auto abilities = tag.getCompound("abilities");
    if (!abilities) return;
    invulnerable = abilities->getBoolean("invulnerable");
    flying = abilities->getBoolean("flying");
    allowFlying = abilities->getBoolean("mayfly");
    creativeMode = abilities->getBoolean("instabuild");
    // Java: flySpeed/walkSpeed only load together when flySpeed exists.
    if (abilities->contains("flySpeed", 99)) {
        flySpeed_ = abilities->getFloat("flySpeed");
        walkSpeed_ = abilities->getFloat("walkSpeed");
    }
    if (abilities->contains("mayBuild", 1)) {
        allowModifyWorld = abilities->getBoolean("mayBuild");
    }
}

} // namespace entity::player
