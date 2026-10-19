#pragma once

#include "util/hit/HitResult.h"

namespace util {
namespace hit {

// Forward declaration for Entity
class Entity;

/**
 * EntityHitResult represents a hit result on an entity.
 */
class EntityHitResult : public HitResult {
public:
    EntityHitResult(Entity* entity, util::math::Vec3d pos)
        : HitResult(Type::ENTITY, pos), entity_(entity) {}

    Entity* getEntity() const { return entity_; }

private:
    Entity* entity_;
};

} // namespace hit
} // namespace util
