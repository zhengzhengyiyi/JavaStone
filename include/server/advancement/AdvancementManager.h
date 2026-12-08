#pragma once

#include "network/packet/AdvancementPackets.h"
#include "util/text/JsonValue.h"

#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace server::advancement {

// ---- Parsed condition model ------------------------------------------
// Covers the condition vocabulary used by the 1.14.4 datapack
// (data/minecraft/advancements): item/entity/block/biome/dimension/recipe/
// effects/distance/durability/slots predicates. Exotic sub-predicates
// (equipment NBT, location-within-entity, cat textures, ...) are parsed
// but ignored — matching is intentionally pragmatic, like a simplified
// Java ItemPredicate/EntityPredicate/LocationPredicate.

struct ItemPredicate {
    int itemId = -1;                 // resolved registry id; -1 = wildcard
    std::vector<int> tagItemIds;     // resolved "tag"/"#tag" members
    int minCount = 1;                // count.min (Java IntRange lower bound)
    bool hasMinCount = false;

    bool empty() const { return itemId < 0 && tagItemIds.empty(); }
};

struct EntityPredicate {
    bool any = true;                 // no constraints at all — matches everything
    std::string type;                // "minecraft:cow" normalized id
    bool isTag = false;              // type was "#minecraft:raiders"
    std::vector<std::string> tagMembers; // resolved entity-type tag members
    // Java EntityPredicate.distance (DistancePredicate): lower bounds only.
    bool hasDistance = false;
    double distanceXMin = -1.0, distanceYMin = -1.0, distanceZMin = -1.0;
    double distanceHorizontalMin = -1.0;
    double distanceAbsoluteMin = -1.0;
    // Java EntityPredicate.location.dimension (uneasy_alliance's ghast-in-
    // overworld check) — the dimension the OTHER entity is in.
    std::string locationDimension;
    // Java EntityPredicate.catType (tame_animal cat textures).
    std::string catType;
    // Java EntityPredicate.equipment — present in voluntary_exile; we
    // don't track mob equipment so a specified equipment block never
    // matches (Java would, but our raiders never spawn bannered anyway).
    bool hasEquipment = false;

    bool matches(const std::string& entityTypeId) const;
    bool matchesWithDistance(const std::string& entityTypeId,
                             double dx, double dy, double dz) const;
    // Full test like EntityPredicate.test(player, entity): type +
    // distance + location dimension + catType + equipment.
    bool matchesEntity(const std::string& entityTypeId,
                       const std::string& entityDimension,
                       const std::string& catTexture,
                       double dx, double dy, double dz) const;
};

struct AdvancementConditions {
    std::string trigger;

    // 'items' (list, every entry must match some slot) / 'item' (single).
    std::vector<ItemPredicate> itemPreds;
    // 'entity' / 'parent' / 'partner' / 'child' (bred_animals) /
    // 'zombie' / 'villager' (cured_zombie_villager) entity predicates.
    EntityPredicate entity;
    EntityPredicate entityPartner;
    EntityPredicate entityChild;
    EntityPredicate zombieEntity;
    EntityPredicate villagerEntity;
    // 'damage'/'killing_blow' attacker-side entity predicate
    // (DamagePredicate.source_entity / DamageSourcePredicate.source_entity).
    EntityPredicate damageAttacker;
    // 'victims' — list of entity predicates (channeled_lightning,
    // killed_by_crossbow).
    std::vector<EntityPredicate> victims;
    // 'killing_blow' (player_killed_entity) / 'damage' (player_hurt_entity,
    // entity_hurt_player): DamageSourcePredicate fields.
    bool projectile = false;
    bool hasProjectile = false;
    bool damageBlocked = false;
    bool hasDamageBlocked = false;
    EntityPredicate directEntity;
    // 'levels' (enchanted_item): IntRange on enchantment levels spent.
    int levelsMin = -1;
    int levelsMax = -1;
    // 'block' / 'blocks': resolved block raw ids.
    std::vector<int> blockIds;
    // 'unique_entity_types' (killed_by_crossbow): minimum distinct types.
    int uniqueEntityTypesMin = 0;
    // 'biome' / 'biomes': biome names, normalized without namespace.
    std::vector<std::string> biomes;
    // 'to' (changed_dimension): dimension name.
    std::string toDimension;
    // 'recipe' (recipe_unlocked).
    std::string recipe;
    // 'effects' (effects_changed): effect ids that must ALL be active.
    std::vector<std::string> effects;
    // 'feature' (location): structure id — unsupported, kept for parity.
    std::string feature;
    // distance predicates: {x|y|horizontal:{min,max}} — only lower bounds
    // are used by the datapack (levitation/nether_travel/sniper_duel).
    double distanceMin = -1.0;
    double distanceYMin = -1.0;
    double distanceHorizontalMin = -1.0;
    // 'level' (construct_beacon): IntRange on beacon level.
    int beaconLevelMin = 0;
    int beaconLevelMax = -1;
    bool hasBeaconLevel = false;
    // 'durability' (item_durability_changed): remaining-durability range.
    int durabilityMin = -1;
    int durabilityMax = -1;
    // 'slots' (inventory_changed): {occupied:{min:N}}.
    int slotsOccupiedMin = 0;
};

struct AdvancementCriterion {
    std::string name;
    AdvancementConditions conditions;
};

struct AdvancementDef {
    std::string id;                 // "namespace:path" registry key
    std::string tab;                // first path segment (story/adventure/...)
    std::string parentId;
    bool hasDisplay = false;
    ::network::packet::s2c::play::AdvancementDisplayData display;
    std::vector<AdvancementCriterion> criteria;   // JSON order preserved
    std::unordered_map<std::string, std::size_t> criterionIndex;
    std::vector<std::vector<std::string>> requirements;
    // rewards
    int rewardExperience = 0;
    std::vector<std::string> rewardRecipes;
    std::vector<std::string> rewardLoot;   // parsed, not applied yet
    // resolved links (set after load)
    const AdvancementDef* parent = nullptr;
    std::vector<const AdvancementDef*> children;

    const AdvancementCriterion* criterion(const std::string& name) const {
        const auto it = criterionIndex.find(name);
        return it == criterionIndex.end() ? nullptr : &criteria[it->second];
    }
};

// Java AdvancementManager: loads data/minecraft/advancements/**/*.json.
// assetRoot follows the RecipeManager convention — the datapack lives in
// <assetRoot>/../data/minecraft (repo layout) or <assetRoot>/data/minecraft.
class AdvancementManager {
public:
    static void initialize(const std::filesystem::path& assetRoot);

    static const std::unordered_map<std::string, AdvancementDef>& all();
    static const AdvancementDef* find(const std::string& id);
    // Insertion order across all tabs, like Java's getAdvancements().
    static const std::vector<const AdvancementDef*>& ordered();
    // Criteria grouped by trigger name for fast event dispatch —
    // equivalent to Java's per-criterion listeners.
    static const std::vector<std::pair<const AdvancementDef*,
                                       const AdvancementCriterion*>>&
        criteriaForTrigger(const std::string& trigger);

private:
    static void loadDirectory(const std::filesystem::path& dir,
                              const std::string& namespacePrefix);
    static AdvancementDef parse(const std::string& id, const Texts::JsonValue& json);
    static AdvancementConditions parseConditions(const Texts::JsonValue& json);
    static ItemPredicate parseItemPredicate(const Texts::JsonValue& json);
    static EntityPredicate parseEntityPredicate(const Texts::JsonValue& json);
    // Shared parser for 'killing_blow' / 'damage' condition objects.
    static void parseDamageLike(const Texts::JsonValue& json,
                                AdvancementConditions& cond);
};

} // namespace server::advancement
