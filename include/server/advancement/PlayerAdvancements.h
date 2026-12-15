#pragma once

#include "server/advancement/AdvancementManager.h"

#include "inventory/ItemStack.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace server::network { class ServerPlayNetworkHandler; }

namespace server::advancement {

// Everything a trigger evaluation needs beyond the parsed conditions.
// IntegratedServer fills this per event; most fields are only read by the
// trigger families that use them (see AdvancementConditions).
struct TriggerContext {
    // Position / world state
    double x = 0.0, y = 0.0, z = 0.0;
    std::string dimension;              // "minecraft:overworld" etc.
    std::string biome;                  // short biome name, "" if unknown
    // enter_block / placed_block
    int blockId = -1;                   // block raw id at the position
    std::string blockName;              // placed block name ("minecraft:x")
    // item-family triggers (consume_item, placed/filled bucket,
    // shot_crossbow, used_totem, fishing_rod_hooked, item_durability_changed,
    // inventory_changed's single-item form)
    int itemId = 0;
    int itemCount = 1;
    int durabilityRemaining = -1;       // item_durability_changed
    // entity-family triggers
    std::string entityType;             // victim / killed / parent / tame type
    std::string entityDimension;        // dimension the other entity is in
    std::string entityCatTexture;       // cat variant (tame_animal catType)
    std::string directEntityType;       // killing_blow/damage direct_entity
    std::string attackerType;           // damage source_entity (attacker)
    bool projectile = false;            // killing_blow/damage is_projectile
    bool damageBlocked = false;         // damage.blocked (deflect_arrow)
    // bred_animals: the two parents and the offspring.
    std::string parentTypeA, parentTypeB, childType;
    // enchanted_item: enchantment levels spent on the item.
    int enchantLevels = 0;
    // Distance between player and the other entity (entity.distance
    // predicates, e.g. sniper_duel's horizontal.min = 50).
    double entityDx = 0.0, entityDy = 0.0, entityDz = 0.0;
    std::vector<std::string> victimTypes;   // channeled_lightning victims
    int victimCount = 0;                    // killed_by_crossbow: kills in volley
    int uniqueEntityTypes = 0;              // killed_by_crossbow distinct count
    // Numeric / misc conditions
    int beaconLevel = 0;
    double distance = 0.0;              // levitation / nether_travel
    double distanceY = 0.0;
    double distanceHorizontal = 0.0;
    std::string recipeId;               // recipe_unlocked
    std::string toDimension;            // changed_dimension target
    // location trigger: name of the structure feature the player is
    // inside ("stronghold"/"fortress"/"endcity"), "" when none.
    std::string featureMatch;
    // effects_changed: currently active effect ids (short names).
    std::vector<std::string> activeEffects;
    // inventory_changed: full 41-slot snapshot (unified slot space).
    std::vector<inventory::ItemStack> inventory;
    int occupiedSlots = -1;             // -1 = compute from inventory
};

// Java PlayerAdvancementTracker: per-player criterion progress, visibility
// and packet emission. All methods run on the server thread (the
// IntegratedServer animal loop / packet dispatch), like Java's
// forceMainThread packet handling.
class PlayerAdvancements {
public:
    PlayerAdvancements() = default;

    // Loads <worldDir>/advancements/<uuid>.json progress (Java's layout).
    // Missing file = fresh player. Call once when the handler attaches.
    void load(const std::filesystem::path& worldDir, const std::string& playerUuid);
    void save(const std::filesystem::path& worldDir, const std::string& playerUuid) const;

    // Java grantCriterion: marks one criterion obtained; on completion
    // applies rewards (XP, recipe unlocks -> recipe_unlocked triggers)
    // and queues visibility/progress updates for sendUpdate().
    bool grantCriterion(const AdvancementDef& advancement,
                        const std::string& criterion,
                        std::function<void(int)> addExperience,
                        std::function<void(const std::string&)> unlockRecipe);

    // Java Criterions.<TRIGGER>.trigger(...): fires every criterion of
    // `triggerName` whose conditions pass against ctx.
    void trigger(const std::string& triggerName, const TriggerContext& ctx,
                 std::function<void(int)> addExperience,
                 std::function<void(const std::string&)> unlockRecipe);

    // Java ServerPlayerEntity.tick -> sendUpdate: emits the delta
    // AdvancementUpdateS2CPacket when anything changed (called every tick).
    void sendUpdate(::server::network::ServerPlayNetworkHandler& handler);

    // Java setDisplayTab: root-with-display advancements become the
    // client's selected tab; emits SelectAdvancementTabS2CPacket.
    void setDisplayTab(const AdvancementDef* tab,
                       ::server::network::ServerPlayNetworkHandler& handler);

    // Java ServerPlayNetworkHandler.onAdvancementTab: OPENED_TAB echoes
    // the tab back via SelectAdvancementTabS2CPacket; CLOSED_SCREEN
    // clears it (Java ignores CLOSED_SCREEN — only OPENED_TAB sets).
    void onTabPacket(bool openedTab, const std::string& tabId,
                     ::server::network::ServerPlayNetworkHandler& handler);

    // Java revokeCriterion: clears a single criterion's progress;
    // returns false when the criterion wasn't obtained. Rewards are
    // NOT rolled back (Java doesn't either).
    bool revokeCriterion(const AdvancementDef& advancement,
                         const std::string& criterion);
    // Java revokeCriterion batch: clears every criterion of the
    // advancement (and its done flag) so /advancement revoke works.
    // Rewards are NOT rolled back (Java doesn't either).
    void revoke(const AdvancementDef& advancement);

    // Test/inspection helpers.
    bool isDone(const std::string& advancementId) const;
    // Entity-selector advancements= support: nullopt when the advancement
    // or criterion is unknown (Java criterionProgress == null); otherwise
    // the criterion's obtained flag.
    std::optional<bool> criterionObtained(
        const std::string& advancementId,
        const std::string& criterion) const;
    float progressFraction(const std::string& advancementId) const;
    bool isVisible(const std::string& advancementId) const;

private:
    struct Progress {
        // criterion name -> {obtained, obtainedAtEpochMillis}
        std::unordered_map<std::string, std::pair<bool, std::int64_t>> criteria;
        bool done = false;
        bool anyObtained = false;
    };

    Progress& progressFor(const AdvancementDef& def);
    const Progress* progressFor(const AdvancementDef& def) const;
    // Read-only lookup that never creates an entry (canSee/sendUpdate
    // paths must not pollute the progress map).
    const Progress* findProgress(const AdvancementDef& def) const;
    void initProgress(const AdvancementDef& def, Progress& p) const;

    bool requirementsMet(const AdvancementDef& def, const Progress& p) const;
    void updateDisplay(const AdvancementDef& def);
    bool canSee(const AdvancementDef& def);
    bool hasChildrenDone(const AdvancementDef& def);

    // Condition matching — one branch per trigger family.
    bool conditionsMatch(const AdvancementConditions& cond,
                         const std::string& triggerName,
                         const TriggerContext& ctx,
                         const std::vector<inventory::ItemStack>& inventory) const;
    bool itemPredicateMatches(const ItemPredicate& pred,
                              const inventory::ItemStack& stack) const;

    // Reward application (called inside grantCriterion on completion).
    void applyRewards(const AdvancementDef& def,
                      std::function<void(int)> addExperience,
                      std::function<void(const std::string&)> unlockRecipe);

    std::unordered_map<std::string, Progress> progress_;
    std::unordered_set<std::string> visible_;
    std::unordered_set<std::string> visibilityUpdates_;
    std::unordered_set<std::string> progressUpdates_;
    const AdvancementDef* currentDisplayTab_ = nullptr;
    bool dirty_ = true;
};

} // namespace server::advancement
