#pragma once

#include "entity/PassiveAnimalEntity.h"
#include "util/Registry.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace entity {

/**
 * EntityTypeDefinition mirrors Java's EntityType registry entry: a
 * namespaced identifier plus the data needed to spawn/render the entity.
 */
struct EntityTypeDefinition {
    // Java EntityType categories we distinguish: living animals vs. the
    // non-living dropped-item entity (EntityType.ITEM).
    enum class Category : std::uint8_t { Animal, Item };

    std::string identifier;        // e.g. "minecraft:cow"
    PassiveAnimalKind kind = PassiveAnimalKind::COW;
    std::string displayName;       // e.g. "Cow"
    Category category = Category::Animal;
};

/**
 * EntityTypes is the entity-type registry — Java's Registries.ENTITY_TYPE.
 * Raw ids match PassiveAnimalKind values so the spawn packet's entityData
 * field stays wire-compatible while being sourced from the registry.
 */
class EntityTypes {
public:
    // Java Registry.register(Registries.ENTITY_TYPE, id, type) equivalent.
    static EntityTypeDefinition& registerType(EntityTypeDefinition def);
    static util::Registry<EntityTypeDefinition>& registry();
    static void initialize();

    static const EntityTypeDefinition* byKind(PassiveAnimalKind kind);
    static const EntityTypeDefinition* byId(int rawId);
    static const EntityTypeDefinition* byIdentifier(std::string_view identifier);
    static int idForKind(PassiveAnimalKind kind);
    static PassiveAnimalKind kindForId(int rawId);
    // Java EntityType.ITEM: the registry id for dropped item entities.
    static int itemEntityTypeId();
    static bool isItemEntityType(int rawId);
    static std::size_t count();
};

} // namespace entity
