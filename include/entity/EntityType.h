#pragma once

#include "entity/PassiveAnimalEntity.h"
#include "util/Registry.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace entity {

/**
 * EntityTypeDefinition mirrors Java's EntityType registry entry: a
 * namespaced identifier plus the data needed to spawn/render the entity.
 */
struct EntityTypeDefinition {
    // Java EntityType categories we distinguish: living animals vs. the
    // non-living dropped-item entity (EntityType.ITEM) vs. wall/floor
    // decoration entities like item frames (EntityType.ITEM_FRAME).
    enum class Category : std::uint8_t { Animal, Monster, Item, Decoration };
    // Which natural-spawn pool the type belongs to (Java biome spawn
    // entries): overworld passive creatures vs. nether monsters.
    enum class SpawnGroup : std::uint8_t {
        None, OverworldPassive, NetherMonster, OverworldMonster
    };

    std::string identifier;        // e.g. "minecraft:cow"
    PassiveAnimalKind kind = PassiveAnimalKind::COW;
    std::string displayName;       // e.g. "Cow"
    Category category = Category::Animal;
    SpawnGroup spawnGroup = SpawnGroup::None;
    // Physics/render stats — mirrors Java EntityType.Builder
    // setDimensions()/attributes so any registered type can size itself.
    float width = 0.6f;
    float height = 1.95f;
    float maxHealth = 10.0f;
    bool fireImmune = false;
    bool flying = false;           // no gravity; hovers at spawn height
    // Entity model id: "" uses the built-in procedural model keyed by
    // identifier; otherwise assets/minecraft/entities/<id>.json is loaded.
    // NOTE: kept before climbsWalls so legacy aggregate initializers that
    // end at the model string still compile (climbsWalls defaults false).
    std::string model;
    // SpiderEntity.climbing: horizontal wall collisions climb upward.
    bool climbsWalls = false;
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
    // Registry raw id for an identifier ("zombie_pigman" or
    // "minecraft:zombie_pigman"); -1 when unknown.
    static int idForIdentifier(std::string_view identifier);
    // Raw ids of all types in a spawn group, in registry order (for spawn
    // selection; resolve with byId).
    static std::vector<int> typeIdsInSpawnGroup(EntityTypeDefinition::SpawnGroup group);
    static int idForKind(PassiveAnimalKind kind);
    static PassiveAnimalKind kindForId(int rawId);
    // Java EntityType.ITEM: the registry id for dropped item entities.
    static int itemEntityTypeId();
    static bool isItemEntityType(int rawId);
    static std::size_t count();
    // Spawn the concrete entity class for a registry id — Java's
    // EntityType.createEntity path. Special-cased subclasses (boats,
    // end crystals, item frames) get their real type so server logic
    // (boarding, break drops, facing) works after world reload; every
    // other id yields a plain PassiveAnimalEntity.
    static std::shared_ptr<PassiveAnimalEntity> createEntity(
        int typeId, std::int32_t id, double x, double y, double z);
};

} // namespace entity
