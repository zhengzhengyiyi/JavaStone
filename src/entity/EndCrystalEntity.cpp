#include "entity/EndCrystalEntity.h"

namespace entity {

EndCrystalEntity::EndCrystalEntity(int typeId, std::int32_t id,
                                   double x, double y, double z)
    : PassiveAnimalEntity(typeId, id, x, y, z) {}

void EndCrystalEntity::tick() {
    // Stationary: only timed state (hurt flash) advances.
    tickStatusEffects();
}

void EndCrystalEntity::tickWithCollision(
    const std::function<bool(const Math::Box&)>& /*collides*/,
    const ai::AiContext& /*context*/) {
    tickStatusEffects();
}

bool EndCrystalEntity::damageEx(float amount, bool explosiveSource) {
    // Java isInvulnerableTo: the invulnerable flag rejects all damage
    // (respawn-state crystals, pre-regen spikes). The dragon-attacker
    // rejection has no equivalent — nothing deals dragon-sourced damage
    // to crystals in this port.
    if (invulnerable_ || isDead()) return false;
    // Java EndCrystalEntity.damage: this.remove() unconditionally — any
    // accepted hit kills, regardless of the damage amount.
    PassiveAnimalEntity::damage(getHealth());
    // Java: !source.isExplosive() -> createExplosion(null, pos, 6.0,
    // DESTROY). Flagged for the fight's dead-sweep notify; kill() and
    // explosion-sourced kills correctly leave it unset.
    if (!explosiveSource) deathExplosionPending_ = true;
    return true;
}

} // namespace entity
