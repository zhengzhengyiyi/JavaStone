#include "entity/EntityType.h"

#include "entity/BoatEntity.h"
#include "entity/EndCrystalEntity.h"
#include "entity/HorseEntity.h"
#include "entity/ItemFrameEntity.h"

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
        // Java AbstractHorseEntity family — rideable with a saddle.
        // Java dims/health: horse/donkey/mule/skeleton/zombie horse
        // 1.4x1.5-1.6, llama/trader_llama 0.9x1.87; health is randomized
        // 15-30 per entity (avg ~22 used here). Horse and donkey spawn
        // naturally in the same biomes as Java's plains spawn entries;
        // the rest only arrive via spawn eggs, /summon or breeding.
        auto horseType = [&](const char* id, const char* name, float w,
                             float h, float hp, Group group) {
            EntityTypeDefinition def;
            def.identifier = id;
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = name;
            def.category = Category::Animal;
            def.spawnGroup = group;
            def.width = w; def.height = h; def.maxHealth = hp;
            reg.registerObject(id, std::move(def));
        };
        horseType("minecraft:horse", "Horse", 1.4f, 1.6f, 22.5f,
                  Group::OverworldPassive);
        horseType("minecraft:donkey", "Donkey", 1.4f, 1.5f, 22.5f,
                  Group::OverworldPassive);
        horseType("minecraft:mule", "Mule", 1.4f, 1.5f, 22.5f, Group::None);
        horseType("minecraft:llama", "Llama", 0.9f, 1.87f, 22.5f,
                  Group::None);
        horseType("minecraft:trader_llama", "Trader Llama", 0.9f, 1.87f,
                  22.5f, Group::None);
        horseType("minecraft:skeleton_horse", "Skeleton Horse", 1.4f, 1.6f,
                  22.5f, Group::None);
        horseType("minecraft:zombie_horse", "Zombie Horse", 1.4f, 1.6f,
                  22.5f, Group::None);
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
        // Java EntityType.ENDER_CRYSTAL: setDimensions(2.0, 2.0) — the
        // 2-block hitbox is what lets rim-placed crystals intersect the
        // respawnDragon check boxes.
        reg.registerObject("minecraft:ender_crystal",
            {"minecraft:ender_crystal", PassiveAnimalKind::COW, "Ender Crystal",
             Category::Monster, Group::None,
             2.0f, 2.0f, 1.0f, false, true, "ender_crystal"});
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
        // Overworld hostile mobs (Java OverworldBiome MONSTER spawn
        // entries). Java dimensions/health: zombie/husk/drowned/
        // zombie_villager 0.6x1.95x20, skeleton/stray 0.6x1.99x20,
        // creeper 0.6x1.7x20, spider 1.4x0.9x16, cave_spider 0.7x0.5x12,
        // slime/magma_cube sized via setMobSize, witch 0.6x1.95x26,
        // phantom 0.9x0.5x20 flying, wither_skeleton 0.7x2.4x20 fire-
        // immune, pillager/vindicator/evoker/illusioner 0.6x1.95x24,
        // vex 0.6x0.8? flying, ravager 1.4x1.95? big melee.
        auto hostile = [&](const char* id, const char* name, float w,
                           float h, float hp, bool fireImmune = false,
                           bool flying = false, bool climbs = false,
                           const char* model = "") {
            EntityTypeDefinition def;
            def.identifier = id;
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = name;
            def.category = Category::Monster;
            def.spawnGroup = Group::OverworldMonster;
            def.width = w; def.height = h; def.maxHealth = hp;
            def.fireImmune = fireImmune; def.flying = flying;
            def.climbsWalls = climbs;
            def.model = model;
            reg.registerObject(id, std::move(def));
        };
        hostile("minecraft:zombie", "Zombie", 0.6f, 1.95f, 20.0f);
        hostile("minecraft:husk", "Husk", 0.6f, 1.95f, 20.0f);
        hostile("minecraft:drowned", "Drowned", 0.6f, 1.95f, 20.0f);
        hostile("minecraft:skeleton", "Skeleton", 0.6f, 1.99f, 20.0f);
        hostile("minecraft:stray", "Stray", 0.6f, 1.99f, 20.0f);
        hostile("minecraft:creeper", "Creeper", 0.6f, 1.7f, 20.0f);
        hostile("minecraft:spider", "Spider", 1.4f, 0.9f, 16.0f, false, false, true);
        hostile("minecraft:cave_spider", "Cave Spider", 0.7f, 0.5f, 12.0f, false, false, true);
        // Java SlimeEntity/MagmaCubeEntity size-1 dims (0.51x0.85);
        // setMobSize scales linearly (size 4 -> 2.04x3.4).
        hostile("minecraft:slime", "Slime", 0.51f, 0.85f, 1.0f);
        hostile("minecraft:witch", "Witch", 0.6f, 1.95f, 26.0f);
        hostile("minecraft:phantom", "Phantom", 0.9f, 0.5f, 20.0f, false, true);
        hostile("minecraft:wither_skeleton", "Wither Skeleton",
                0.7f, 2.4f, 20.0f, true);
        hostile("minecraft:pillager", "Pillager", 0.6f, 1.95f, 24.0f);
        hostile("minecraft:vindicator", "Vindicator", 0.6f, 1.95f, 24.0f);
        hostile("minecraft:evoker", "Evoker", 0.6f, 1.95f, 24.0f);
        hostile("minecraft:illusioner", "Illusioner", 0.6f, 1.95f, 24.0f);
        hostile("minecraft:vex", "Vex", 0.6f, 0.8f, 14.0f, false, true);
        hostile("minecraft:ravager", "Ravager", 1.4f, 1.95f, 100.0f);
        // Nether additions (Java NetherBiome MONSTER entries).
        auto netherHostile = [&](const char* id, const char* name, float w,
                                 float h, float hp, bool fireImmune = false,
                                 bool flying = false) {
            EntityTypeDefinition def;
            def.identifier = id;
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = name;
            def.category = Category::Monster;
            def.spawnGroup = Group::NetherMonster;
            def.width = w; def.height = h; def.maxHealth = hp;
            def.fireImmune = fireImmune; def.flying = flying;
            reg.registerObject(id, std::move(def));
        };
        netherHostile("minecraft:magma_cube", "Magma Cube",
                      0.51f, 0.85f, 1.0f, true);
        // Bastion templates place these entities directly (Java
        // bastion/mobs pools); dimensions and health match EntityType and
        // each mob's attribute builder in minecraftsource.
        netherHostile("minecraft:piglin", "Piglin", 0.6f, 1.95f, 16.0f);
        netherHostile("minecraft:piglin_brute", "Piglin Brute", 0.6f, 1.95f, 50.0f);
        netherHostile("minecraft:hoglin", "Hoglin", 1.3964844f, 1.4f, 40.0f);
        // Java ARROW — skeleton/stray/drowned/pillager projectile.
        // Category::Monster keeps it out of loot/ despawn-animal paths;
        // ArrowEntity drives its own flight like FireballEntity.
        {
            EntityTypeDefinition def;
            def.identifier = "minecraft:arrow";
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = "Arrow";
            def.category = Category::Monster;
            def.width = 0.5f; def.height = 0.5f; def.maxHealth = 1.0f;
            reg.registerObject("minecraft:arrow", std::move(def));
        }
        // Java TRIDENT — thrown trident projectile (TridentEntity).
        // Same Category::Monster treatment as ARROW; ArrowEntity drives
        // its flight until loyalty/pickup are ported.
        {
            EntityTypeDefinition def;
            def.identifier = "minecraft:trident";
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = "Trident";
            def.category = Category::Monster;
            def.width = 0.5f; def.height = 0.5f; def.maxHealth = 1.0f;
            reg.registerObject("minecraft:trident", std::move(def));
        }
        // Java ITEM_FRAME — wall/floor decoration holding one item.
        // SpawnGroup::None: servers spawn it, never natural generation.
        // 12x12 px frame (~0.375 block) with 1/16 depth like Java's
        // getWidthPixels/getHeightPixels.
        reg.registerObject("minecraft:item_frame",
            {"minecraft:item_frame", PassiveAnimalKind::PIG, "Item Frame",
             Category::Decoration, Group::None,
             0.4f, 0.4f, 0.0f, false, false, "item_frame"});
        // Java BOAT — passenger vehicle (BoatEntity). Java dimensions
        // 1.375 x 0.5625; SpawnGroup::None so it only exists via items.
        // model "boat" -> assets/minecraft/entities/boat.json; the wood
        // variant picks textures/entity/boat/<type>.png at render time.
        reg.registerObject("minecraft:boat",
            {"minecraft:boat", PassiveAnimalKind::PIG, "Boat",
             Category::Decoration, Group::None,
             1.375f, 0.5625f, 40.0f, false, false, "boat"});
        // Java passive/neutral mobs added in later versions — dims/health
        // mirror EntityType.Builder. JSON models live in
        // assets/minecraft/entities/<id>.json (tools/gen_mob_models.py).
        auto passive = [&](const char* id, const char* name, float w,
                           float h, float hp, Group group = Group::None,
                           bool flying = false, const char* model = "") {
            EntityTypeDefinition def;
            def.identifier = id;
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = name;
            def.category = Category::Animal;
            def.spawnGroup = group;
            def.width = w; def.height = h; def.maxHealth = hp;
            def.flying = flying; def.model = model;
            reg.registerObject(id, std::move(def));
        };
        passive("minecraft:wolf", "Wolf", 0.6f, 0.85f, 8.0f,
                Group::OverworldPassive);
        passive("minecraft:polar_bear", "Polar Bear", 1.4f, 1.4f, 30.0f,
                Group::OverworldPassive);
        passive("minecraft:panda", "Panda", 1.3f, 1.25f, 16.0f);
        passive("minecraft:rabbit", "Rabbit", 0.4f, 0.5f, 3.0f,
                Group::OverworldPassive);
        passive("minecraft:chicken", "Chicken", 0.4f, 0.7f, 4.0f,
                Group::OverworldPassive);
        passive("minecraft:bat", "Bat", 0.5f, 0.9f, 6.0f, Group::None, true);
        passive("minecraft:snow_golem", "Snow Golem", 0.7f, 1.9f, 4.0f);
        passive("minecraft:cod", "Cod", 0.5f, 0.3f, 3.0f);
        passive("minecraft:salmon", "Salmon", 0.7f, 0.4f, 3.0f);
        passive("minecraft:pufferfish", "Pufferfish", 0.7f, 0.7f, 3.0f);
        passive("minecraft:tropical_fish", "Tropical Fish", 0.5f, 0.4f, 3.0f);
        passive("minecraft:squid", "Squid", 0.95f, 0.95f, 10.0f);
        passive("minecraft:dolphin", "Dolphin", 0.9f, 0.6f, 10.0f);
        passive("minecraft:turtle", "Turtle", 1.2f, 0.4f, 12.0f);
        passive("minecraft:mooshroom", "Mooshroom", 0.9f, 1.4f, 10.0f,
                Group::OverworldPassive, false, "minecraft:cow");
        passive("minecraft:wandering_trader", "Wandering Trader",
                0.6f, 1.95f, 20.0f, Group::None, false, "minecraft:villager");
        // Java GUARDIAN — ocean monument guardian; SpawnGroup::None
        // (monuments aren't generated yet), hostile melee approximation.
        {
            EntityTypeDefinition def;
            def.identifier = "minecraft:guardian";
            def.kind = PassiveAnimalKind::PIG;
            def.displayName = "Guardian";
            def.category = Category::Monster;
            def.spawnGroup = Group::None;
            def.width = 0.85f; def.height = 0.85f; def.maxHealth = 30.0f;
            reg.registerObject("minecraft:guardian", std::move(def));
        }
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

std::shared_ptr<PassiveAnimalEntity> EntityTypes::createEntity(
    int typeId, std::int32_t id, double x, double y, double z) {
    const EntityTypeDefinition* def = byId(typeId);
    const std::string_view idName =
        def ? std::string_view(def->identifier) : std::string_view{};
    if (idName == "minecraft:boat") {
        return std::make_shared<BoatEntity>(typeId, id, x, y, z);
    }
    if (idName == "minecraft:ender_crystal") {
        return std::make_shared<EndCrystalEntity>(typeId, id, x, y, z);
    }
    if (idName == "minecraft:item_frame") {
        return std::make_shared<ItemFrameEntity>(typeId, id, x, y, z);
    }
    if (idName == "minecraft:horse" || idName == "minecraft:donkey" ||
        idName == "minecraft:mule" || idName == "minecraft:llama" ||
        idName == "minecraft:trader_llama" ||
        idName == "minecraft:skeleton_horse" ||
        idName == "minecraft:zombie_horse") {
        return std::make_shared<HorseEntity>(typeId, id, x, y, z);
    }
    return std::make_shared<PassiveAnimalEntity>(typeId, id, x, y, z);
}

} // namespace entity
