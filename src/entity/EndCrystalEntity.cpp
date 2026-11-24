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

} // namespace entity
