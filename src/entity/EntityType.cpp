#include "entity/EntityType.h"

#include <cctype>
#include <utility>

namespace entity {

namespace {

std::string displayNameFor(const std::string& identifier) {
    std::string name = identifier.substr(identifier.find(':') + 1);
    bool capitalize = true;
    for (char& c : name) {
        if (c == '_') {
            c = ' ';
            capitalize = true;
        } else if (capitalize) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            capitalize = false;
        }
    }
    return name;
}

} // namespace

util::Registry<EntityTypeDefinition>& EntityTypes::registry() {
    static util::Registry<EntityTypeDefinition> reg;
    static std::once_flag once;
    std::call_once(once, [&] {
        // Register in PassiveAnimalKind order so rawId == kind value.
        using Group = EntityTypeDefinition::SpawnGroup;
        using Category = EntityTypeDefinition::Category;
        reg.registerObject("minecraft:cow",   {"minecraft:cow",   PassiveAnimalKind::COW,   "Cow",
                                               Category::Animal, Group::OverworldPassive,
                                               0.9f, 1.4f, 10.0f});
        reg.registerObject("minecraft:sheep", {"minecraft:sheep", PassiveAnimalKind::SHEEP, "Sheep",
                                               Category::Animal, Group::OverworldPassive,
                                               0.9f, 1.3f, 8.0f});
        reg.registerObject("minecraft:pig",   {"minecraft:pig",   PassiveAnimalKind::PIG,   "Pig",
                                               Category::Animal, Group::OverworldPassive,
                                               0.9f, 0.9f, 10.0f});
        // Java EntityType.ITEM — non-living dropped item entity.
        reg.registerObject("minecraft:item",  {"minecraft:item",  PassiveAnimalKind::COW,   "Item",
                                               Category::Item});
        // Nether monsters (Java NetherBiome spawn entries: zombie pigman
        // weight 100, ghast weight 50 — ZOMBIE_PIGMAN 0.6x1.95 fire-immune,
        // GHAST 4x4 fire-immune flying).
        reg.registerObject("minecraft:zombie_pigman",
            {"minecraft:zombie_pigman", PassiveAnimalKind::PIG, "Zombie Pigman",
             Category::Monster, Group::NetherMonster,
             0.6f, 1.95f, 20.0f, true, false, "minecraft:zombie_pigman"});
        reg.registerObject("minecraft:ghast",
            {"minecraft:ghast", PassiveAnimalKind::COW, "Ghast",
             Category::Monster, Group::NetherMonster,
             4.0f, 4.0f, 10.0f, true, true, "minecraft:ghast"});
        // Java SILVERFISH — stronghold spawner mob; SpawnGroup::None so
        // it never natural-spawns (Java spawns it only via spawners).
        reg.registerObject("minecraft:silverfish",
            {"minecraft:silverfish", PassiveAnimalKind::PIG, "Silverfish",
             Category::Monster, Group::None,
             0.5f, 0.3f, 8.0f, false, false, "minecraft:silverfish"});
        // Java BLAZE — nether fortress spawner mob. SpawnGroup::None: it
        // only exists through blaze spawners (and /summon), never natural
        // spawns. 20 HP, fire-immune, flying like Java's FlyingEntity.
        reg.registerObject("minecraft:blaze",
            {"minecraft:blaze", PassiveAnimalKind::PIG, "Blaze",
             Category::Monster, Group::None,
             0.6f, 1.8f, 20.0f, true, true, "blaze"});
        // Java ENDERMAN — hostile neutral mob (stare aggro, melee, teleport).
        // 40 HP like Java; tall 2.9-block humanoid.
        reg.registerObject("minecraft:enderman",
            {"minecraft:enderman", PassiveAnimalKind::PIG, "Enderman",
             Category::Monster, Group::None,
             0.6f, 2.9f, 40.0f, false, false, "enderman"});
        // Java SMALL_FIREBALL — the blaze's projectile. Flying flag is
        // informational only; FireballEntity drives its own motion.
        reg.registerObject("minecraft:small_fireball",
            {"minecraft:small_fireball", PassiveAnimalKind::PIG, "Small Fireball",
             Category::Monster, Group::None,
             0.5f, 0.5f, 1.0f, false, true, "small_fireball"});
        // Java DRAGON_FIREBALL — the Ender Dragon's strafe projectile.
        // Same FireballEntity flight; 6 damage + lingering breath cloud
        // on impact (see FireballEntity::onImpact).
        reg.registerObject("minecraft:dragon_fireball",
            {"minecraft:dragon_fireball", PassiveAnimalKind::PIG, "Dragon Fireball",
             Category::Monster, Group::None,
             0.5f, 0.5f, 1.0f, false, true, "dragon_fireball"});
        // Java ENDER_DRAGON — the End boss. SpawnGroup::None: it only
        // exists through the EnderDragonFight spawn, never naturally.
        // 200 HP like Java; fire-immune and flying.
        // Java ENDER_DRAGON — setDimensions(16, 8); attacks in Java
        // target the dragon's part entities, approximated here by the
        // full-size bounding box.
        reg.registerObject("minecraft:ender_dragon",
            {"minecraft:ender_dragon", PassiveAnimalKind::COW, "Ender Dragon",
             Category::Monster, Group::None,
             16.0f, 8.0f, 200.0f, true, true, "ender_dragon"});
        // Java END_CRYSTAL — decorative End crystal atop guarded spikes;
        // damageable like Java (crystals are attackable entities).
        reg.registerObject("minecraft:ender_crystal",
            {"minecraft:ender_crystal", PassiveAnimalKind::COW, "Ender Crystal",
             Category::Monster, Group::None,
             1.0f, 2.0f, 1.0f, false, true, "ender_crystal"});
        // Java VILLAGER / ZOMBIE_VILLAGER — 1.14 village NPCs. SpawnGroup::None:
        // villages aren't generated yet, so they only arrive via server spawns
        // (or future /summon). 20 HP, villager dimensions 0.6x1.95.
        reg.registerObject("minecraft:villager",
            {"minecraft:villager", PassiveAnimalKind::PIG, "Villager",
             Category::Animal, Group::None,
             0.6f, 1.95f, 20.0f, false, false, "villager"});
        reg.registerObject("minecraft:zombie_villager",
            {"minecraft:zombie_villager", PassiveAnimalKind::PIG, "Zombie Villager",
             Category::Monster, Group::None,
             0.6f, 1.95f, 20.0f, false, false, "zombie_villager"});
        // Java IRON_GOLEM — village guardian. Category::Animal so it never
        // despawns; 100 HP, 1.4x2.7 like Java's EntityType dimensions.
        // SpawnGroup::None: villages spawn it via generateVillageSpawns.
        reg.registerObject("minecraft:iron_golem",
            {"minecraft:iron_golem", PassiveAnimalKind::PIG, "Iron Golem",
             Category::Animal, Group::None,
             1.4f, 2.7f, 100.0f, false, false, "iron_golem"});
        // Java ITEM_FRAME — wall/floor decoration holding one item.
        // SpawnGroup::None: servers spawn it, never natural generation.
        // 12x12 px frame (~0.375 block) with 1/16 depth like Java's
        // getWidthPixels/getHeightPixels.
        reg.registerObject("minecraft:item_frame",
            {"minecraft:item_frame", PassiveAnimalKind::PIG, "Item Frame",
             Category::Decoration, Group::None,
             0.4f, 0.4f, 0.0f, false, false, "item_frame"});
    });
    return reg;
}

void EntityTypes::initialize() {
    (void)registry(); // force lazy registration
}

EntityTypeDefinition& EntityTypes::registerType(EntityTypeDefinition def) {
    if (def.displayName.empty()) def.displayName = displayNameFor(def.identifier);
    return registry().registerObject(def.identifier, std::move(def));
}

const EntityTypeDefinition* EntityTypes::byKind(PassiveAnimalKind kind) {
    return registry().value(static_cast<int>(kind));
}

const EntityTypeDefinition* EntityTypes::byId(int rawId) {
    return registry().value(rawId);
}

int EntityTypes::idForIdentifier(std::string_view identifier) {
    std::string needle(identifier);
    constexpr std::string_view prefix = "minecraft:";
    if (needle.rfind(prefix, 0) != 0) needle = std::string(prefix) + needle;
    return registry().getId(needle);
}

std::vector<int> EntityTypes::typeIdsInSpawnGroup(EntityTypeDefinition::SpawnGroup group) {
    std::vector<int> result;
    for (const auto& entry : registry().entries()) {
        if (entry.value.spawnGroup == group) result.push_back(entry.rawId);
    }
    return result;
}

const EntityTypeDefinition* EntityTypes::byIdentifier(std::string_view identifier) {
    std::string needle(identifier);
    constexpr std::string_view prefix = "minecraft:";
    if (needle.rfind(prefix, 0) != 0) needle = std::string(prefix) + needle;
    return registry().value(needle);
}

int EntityTypes::idForKind(PassiveAnimalKind kind) {
    return static_cast<int>(kind);
}

PassiveAnimalKind EntityTypes::kindForId(int rawId) {
    if (const EntityTypeDefinition* def = byId(rawId)) return def->kind;
    return PassiveAnimalKind::COW;
}

int EntityTypes::itemEntityTypeId() {
    return registry().getId("minecraft:item");
}

bool EntityTypes::isItemEntityType(int rawId) {
    const EntityTypeDefinition* def = byId(rawId);
    return def && def->category == EntityTypeDefinition::Category::Item;
}

std::size_t EntityTypes::count() {
    return registry().size();
}

} // namespace entity
