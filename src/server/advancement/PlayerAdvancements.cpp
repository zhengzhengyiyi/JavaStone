#include "server/advancement/PlayerAdvancements.h"

#include "network/packet/AdvancementPackets.h"
#include "network/packet/AdvancementTabC2SPacket.h"
#include "server/network/ServerPlayNetworkHandler.h"
#include "util/Logger.h"
#include "world/structure/StructureManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>

namespace server::advancement {
namespace {

std::int64_t epochMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

// Java's feature ids in location conditions use the structure registry
// names; the datapack spells the end city "endcity".
std::string canonicalFeature(const std::string& name) {
    if (name == "endcity") return "end_city";
    return name;
}

} // namespace

void PlayerAdvancements::load(const std::filesystem::path& worldDir,
                              const std::string& playerUuid) {
    progress_.clear();
    visible_.clear();
    visibilityUpdates_.clear();
    progressUpdates_.clear();
    currentDisplayTab_ = nullptr;
    dirty_ = true;

    const auto file = worldDir / "advancements" /
        (playerUuid.empty() ? "player.json" : playerUuid + ".json");
    if (std::filesystem::is_regular_file(file)) {
        try {
            std::ifstream in(file);
            std::ostringstream ss;
            ss << in.rdbuf();
            const auto root = Texts::JsonValue::parse(ss.str());
            // Format: {advId: {"criteria": {name: epochMs}, "done": bool}}
            if (root.isObject()) {
                for (const auto& [id, entry] : root.asObject()) {
                    const AdvancementDef* def = AdvancementManager::find(id);
                    if (!def) {
                        ::util::Logger::warn("Advancement",
                            "ignored unknown advancement '" + id +
                            "' in " + file.string());
                        continue;
                    }
                    Progress& p = progressFor(*def);
                    if (entry.isObject()) {
                        if (entry.contains("done") && entry.at("done").isBool() &&
                            entry.at("done").asBool()) {
                            // Mark every criterion obtained so isDone holds.
                            for (const auto& crit : def->criteria)
                                p.criteria[crit.name] = {true, epochMillis()};
                            p.anyObtained = !def->criteria.empty();
                            p.done = true;
                        }
                        if (entry.contains("criteria") &&
                            entry.at("criteria").isObject()) {
                            for (const auto& [critName, ts] :
                                 entry.at("criteria").asObject()) {
                                auto it = p.criteria.find(critName);
                                if (it == p.criteria.end()) continue;
                                it->second.first = true;
                                it->second.second = ts.isNumber()
                                    ? static_cast<std::int64_t>(ts.asNumber())
                                    : epochMillis();
                                p.anyObtained = true;
                            }
                        }
                    }
                }
            }
        } catch (const std::exception& e) {
            ::util::Logger::error("Advancement",
                "couldn't parse " + file.string() + ": " + e.what());
        }
    }

    // Java load() ends with beginTrackingAllAdvancements: every
    // advancement the player can see becomes visible and queued for the
    // join packet; visible advancements with obtained criteria also send
    // their progress (fresh tracker = everything is "new").
    for (const AdvancementDef* def : AdvancementManager::ordered()) {
        if (!def->criteria.empty()) continue;
        // Java grants criterion "" (a no-op obtain) then applies rewards
        // unconditionally — empty-criteria advancements pay out once.
        applyRewards(*def, [](int) {}, [](const std::string&) {});
    }
    for (auto& [id, p] : progress_) {
        const AdvancementDef* def = AdvancementManager::find(id);
        if (def && requirementsMet(*def, p)) {
            p.done = true;
            updateDisplay(*def);
        }
    }
    for (const AdvancementDef* def : AdvancementManager::ordered()) {
        if (canSee(*def)) {
            visible_.insert(def->id);
            visibilityUpdates_.insert(def->id);
            const Progress* p = findProgress(*def);
            if (p && p->anyObtained) progressUpdates_.insert(def->id);
        }
    }
}

void PlayerAdvancements::save(const std::filesystem::path& worldDir,
                              const std::string& playerUuid) const {
    Texts::JsonValue::Object root;
    for (const auto& [id, p] : progress_) {
        if (!p.anyObtained) continue;
        Texts::JsonValue::Object entry;
        Texts::JsonValue::Object criteria;
        for (const auto& [name, prog] : p.criteria) {
            if (!prog.first) continue;
            criteria[name] =
                Texts::JsonValue(static_cast<double>(prog.second));
        }
        entry["criteria"] = Texts::JsonValue(criteria);
        entry["done"] = Texts::JsonValue(p.done);
        root[id] = Texts::JsonValue(entry);
    }
    const auto dir = worldDir / "advancements";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto file = dir / (playerUuid.empty() ? "player.json"
                                                 : playerUuid + ".json");
    std::ofstream out(file, std::ios::trunc);
    if (!out) {
        ::util::Logger::error("Advancement",
            "couldn't save " + file.string());
        return;
    }
    out << Texts::JsonValue(root).dump();
}

PlayerAdvancements::Progress&
PlayerAdvancements::progressFor(const AdvancementDef& def) {
    auto it = progress_.find(def.id);
    if (it == progress_.end()) {
        it = progress_.emplace(def.id, Progress{}).first;
        initProgress(def, it->second);
    }
    return it->second;
}

const PlayerAdvancements::Progress*
PlayerAdvancements::progressFor(const AdvancementDef& def) const {
    const auto it = progress_.find(def.id);
    return it == progress_.end() ? nullptr : &it->second;
}

const PlayerAdvancements::Progress*
PlayerAdvancements::findProgress(const AdvancementDef& def) const {
    return progressFor(def);
}

void PlayerAdvancements::initProgress(const AdvancementDef& def,
                                      Progress& p) const {
    for (const auto& crit : def.criteria)
        p.criteria.emplace(crit.name, std::make_pair(false, 0));
    p.done = false;
    p.anyObtained = false;
}

bool PlayerAdvancements::requirementsMet(const AdvancementDef& def,
                                         const Progress& p) const {
    // Java AdvancementProgress.isDone: requirements.length == 0 -> false.
    if (def.requirements.empty()) return false;
    for (const auto& row : def.requirements) {
        bool rowMet = false;
        for (const auto& name : row) {
            const auto it = p.criteria.find(name);
            if (it != p.criteria.end() && it->second.first) {
                rowMet = true;
                break;
            }
        }
        if (!rowMet) return false;
    }
    return true;
}

void PlayerAdvancements::updateDisplay(const AdvancementDef& def) {
    const bool canSeeNow = canSee(def);
    const bool wasVisible = visible_.count(def.id) != 0;
    if (canSeeNow && !wasVisible) {
        visible_.insert(def.id);
        visibilityUpdates_.insert(def.id);
        if (progress_.count(def.id)) progressUpdates_.insert(def.id);
    } else if (!canSeeNow && wasVisible) {
        visible_.erase(def.id);
        visibilityUpdates_.insert(def.id);
    }
    if (canSeeNow != wasVisible && def.parent)
        updateDisplay(*def.parent);
    for (const AdvancementDef* child : def.children)
        updateDisplay(*child);
}

bool PlayerAdvancements::canSee(const AdvancementDef& def) {
    const AdvancementDef* current = &def;
    for (int i = 0; current != nullptr && i <= 2;
         current = current->parent, ++i) {
        if (i == 0 && hasChildrenDone(*current)) return true;
        if (!current->hasDisplay) return false;
        const Progress* p = findProgress(*current);
        if (p && requirementsMet(*current, *p)) return true;
        if (!current->display.hidden) continue;
        return false;
    }
    return false;
}

bool PlayerAdvancements::hasChildrenDone(const AdvancementDef& def) {
    const Progress* p = findProgress(def);
    if (p && requirementsMet(def, *p)) return true;
    for (const AdvancementDef* child : def.children) {
        if (hasChildrenDone(*child)) return true;
    }
    return false;
}

bool PlayerAdvancements::grantCriterion(
    const AdvancementDef& advancement, const std::string& criterion,
    std::function<void(int)> addExperience,
    std::function<void(const std::string&)> unlockRecipe) {
    Progress& p = progressFor(advancement);
    const bool wasDone = p.done;
    auto it = p.criteria.find(criterion);
    if (it == p.criteria.end() || it->second.first) return false;

    it->second = {true, epochMillis()};
    p.anyObtained = true;
    progressUpdates_.insert(advancement.id);

    const bool nowDone = requirementsMet(advancement, p);
    if (nowDone) {
        p.done = true;
        if (!wasDone) applyRewards(advancement, addExperience, unlockRecipe);
        updateDisplay(advancement);
    }
    // ::util::Logger::info("Adv", "granted " + advancement.id + "/" +
    //     criterion + (nowDone ? " (done)" : ""));
    return true;
}

void PlayerAdvancements::applyRewards(
    const AdvancementDef& def, std::function<void(int)> addExperience,
    std::function<void(const std::string&)> unlockRecipe) {
    if (def.rewardExperience > 0 && addExperience)
        addExperience(def.rewardExperience);
    for (const auto& recipe : def.rewardRecipes) {
        if (unlockRecipe) unlockRecipe(recipe);
    }
    // Loot-table rewards are parsed but not applied: Java's
    // LootTableAdvancementRewards spawns loot in the world — out of scope
    // for the private protocol's current loot pipeline.
}

bool PlayerAdvancements::revokeCriterion(
    const AdvancementDef& advancement, const std::string& criterion) {
    Progress& p = progressFor(advancement);
    auto it = p.criteria.find(criterion);
    if (it == p.criteria.end() || !it->second.first) return false;
    it->second = {false, 0};
    progressUpdates_.insert(advancement.id);
    // Recompute done/anyObtained like Java's updateAchievement path.
    p.done = requirementsMet(advancement, p);
    p.anyObtained = false;
    for (const auto& [name, state] : p.criteria) {
        if (state.first) { p.anyObtained = true; break; }
    }
    visibilityUpdates_.insert(advancement.id);
    dirty_ = true;
    return true;
}

void PlayerAdvancements::revoke(const AdvancementDef& advancement) {
    Progress& p = progressFor(advancement);
    bool changed = false;
    for (auto& [name, state] : p.criteria) {
        if (state.first) {
            state = {false, 0};
            changed = true;
        }
    }
    if (!changed && !p.done) return;
    p.done = false;
    p.anyObtained = false;
    progressUpdates_.insert(advancement.id);
    visibilityUpdates_.insert(advancement.id);
    dirty_ = true;
}

void PlayerAdvancements::trigger(
    const std::string& triggerName, const TriggerContext& ctx,
    std::function<void(int)> addExperience,
    std::function<void(const std::string&)> unlockRecipe) {
    for (const auto& [def, crit] :
         AdvancementManager::criteriaForTrigger(triggerName)) {
        const Progress* existing = findProgress(*def);
        if (existing) {
            const auto cit = existing->criteria.find(crit->name);
            if (cit != existing->criteria.end() && cit->second.first)
                continue; // already obtained
        }
        if (!conditionsMatch(crit->conditions, triggerName, ctx,
                             ctx.inventory))
            continue;
        grantCriterion(*def, crit->name, addExperience, unlockRecipe);
    }
}

bool PlayerAdvancements::itemPredicateMatches(
    const ItemPredicate& pred, const inventory::ItemStack& stack) const {
    if (stack.isEmpty()) return false;
    if (!pred.empty()) {
        bool idMatch = pred.itemId >= 0 && stack.item == pred.itemId;
        bool tagMatch = false;
        if (!idMatch && !pred.tagItemIds.empty()) {
            tagMatch = std::find(pred.tagItemIds.begin(),
                                 pred.tagItemIds.end(), stack.item) !=
                       pred.tagItemIds.end();
        }
        if (!idMatch && !tagMatch) return false;
    }
    if (pred.hasMinCount && stack.count < pred.minCount) return false;
    return true;
}

bool PlayerAdvancements::conditionsMatch(
    const AdvancementConditions& cond, const std::string& triggerName,
    const TriggerContext& ctx,
    const std::vector<inventory::ItemStack>& inventory) const {
    // ---- item predicates ----
    // Java ItemPredicate.test(stack): a predicate with no item/tag is a
    // wildcard; every listed predicate must match at least one slot.
    auto itemsMatch = [&](const std::vector<inventory::ItemStack>& slots) {
        for (const auto& pred : cond.itemPreds) {
            bool found = false;
            for (const auto& stack : slots) {
                if (itemPredicateMatches(pred, stack)) { found = true; break; }
            }
            if (!found) return false;
        }
        return true;
    };
    // Single-stack variant: the trigger carries one item (the consumed /
    // traded / enchanted / fired item).
    auto singleItemMatch = [&]() {
        const inventory::ItemStack stack{ctx.itemId, ctx.itemCount};
        return itemsMatch({stack});
    };
    // Java EntityPredicate.test(player, entity) with ctx distances.
    auto entityMatch = [&](const EntityPredicate& p) {
        return p.matchesEntity(ctx.entityType, ctx.entityDimension,
                               ctx.entityCatTexture,
                               ctx.entityDx, ctx.entityDy, ctx.entityDz);
    };
    // DamageSourcePredicate fields shared by killing_blow / damage.
    auto damageSourceMatch = [&]() {
        if (cond.hasProjectile && ctx.projectile != cond.projectile)
            return false;
        if (cond.hasDamageBlocked && ctx.damageBlocked != cond.damageBlocked)
            return false;
        if (!cond.directEntity.any &&
            !cond.directEntity.matches(ctx.directEntityType))
            return false;
        if (!cond.damageAttacker.any &&
            !cond.damageAttacker.matches(ctx.attackerType))
            return false;
        return true;
    };

    if (triggerName == "inventory_changed") {
        if (!itemsMatch(inventory)) return false;
        if (cond.slotsOccupiedMin > 0) {
            int occupied = ctx.occupiedSlots >= 0 ? ctx.occupiedSlots : 0;
            if (ctx.occupiedSlots < 0) {
                for (const auto& s : inventory) if (!s.isEmpty()) ++occupied;
            }
            if (occupied < cond.slotsOccupiedMin) return false;
        }
        return true;
    }

    // ---- single-item triggers ----
    // consume_item, filled_bucket, shot_crossbow, used_totem,
    // fishing_rod_hooked (item = caught fish), villager_trade (item =
    // sold stack).
    if (triggerName == "consume_item" || triggerName == "filled_bucket" ||
        triggerName == "shot_crossbow" || triggerName == "used_totem" ||
        triggerName == "fishing_rod_hooked" || triggerName == "villager_trade") {
        return singleItemMatch();
    }
    if (triggerName == "enchanted_item") {
        if (!singleItemMatch()) return false;
        if (cond.levelsMin >= 0 && ctx.enchantLevels < cond.levelsMin)
            return false;
        if (cond.levelsMax >= 0 && ctx.enchantLevels > cond.levelsMax)
            return false;
        return true;
    }
    if (triggerName == "item_durability_changed") {
        if (!singleItemMatch()) return false;
        if (ctx.durabilityRemaining >= 0) {
            if (cond.durabilityMin >= 0 &&
                ctx.durabilityRemaining < cond.durabilityMin) return false;
            if (cond.durabilityMax >= 0 &&
                ctx.durabilityRemaining > cond.durabilityMax) return false;
        }
        return true;
    }

    // ---- block triggers (enter_block / placed_block) ----
    if (triggerName == "placed_block" || triggerName == "enter_block") {
        if (cond.blockIds.empty()) return true;
        return std::find(cond.blockIds.begin(), cond.blockIds.end(),
                         ctx.blockId) != cond.blockIds.end();
    }

    // ---- dimension ----
    if (triggerName == "changed_dimension") {
        if (cond.toDimension.empty()) return true;
        const std::string to = cond.toDimension;
        const std::string actual = ctx.toDimension;
        return to == actual ||
               (to == "overworld" && actual == "minecraft:overworld") ||
               (to == "the_nether" && actual == "minecraft:the_nether") ||
               (to == "the_end" && actual == "minecraft:the_end");
    }

    // ---- recipe ----
    if (triggerName == "recipe_unlocked") {
        if (cond.recipe.empty()) return true;
        return cond.recipe == ctx.recipeId;
    }

    // ---- effects ----
    if (triggerName == "effects_changed") {
        for (const auto& effect : cond.effects) {
            if (std::find(ctx.activeEffects.begin(), ctx.activeEffects.end(),
                          effect) == ctx.activeEffects.end())
                return false;
        }
        return true;
    }

    // ---- location (polled): biome + structure feature ----
    if (triggerName == "location") {
        if (!cond.biomes.empty()) {
            if (ctx.biome.empty() ||
                std::find(cond.biomes.begin(), cond.biomes.end(), ctx.biome) ==
                    cond.biomes.end())
                return false;
        }
        if (!cond.feature.empty()) {
            if (ctx.featureMatch.empty() ||
                canonicalFeature(cond.feature) != ctx.featureMatch)
                return false;
        }
        return true;
    }

    // ---- kill/hurt triggers ----
    // OnKilledCriterion: entity predicate (victim for player_killed_entity,
    // killer for entity_killed_player) + DamageSourcePredicate.
    if (triggerName == "player_killed_entity" ||
        triggerName == "entity_killed_player") {
        if (!cond.entity.any && !entityMatch(cond.entity)) return false;
        return damageSourceMatch();
    }
    // PlayerHurtEntityCriterion / EntityHurtPlayerCriterion:
    // DamagePredicate (type + blocked + source_entity) + optional victim
    // entity predicate (player_hurt_entity only).
    if (triggerName == "player_hurt_entity" ||
        triggerName == "entity_hurt_player") {
        if (!cond.entity.any && !entityMatch(cond.entity)) return false;
        return damageSourceMatch();
    }

    // ---- tame / summon / cure ----
    if (triggerName == "tame_animal" || triggerName == "summoned_entity") {
        return cond.entity.any || entityMatch(cond.entity);
    }
    if (triggerName == "cured_zombie_villager") {
        if (!cond.zombieEntity.any &&
            !cond.zombieEntity.matchesEntity(ctx.entityType,
                                             ctx.entityDimension,
                                             ctx.entityCatTexture,
                                             ctx.entityDx, ctx.entityDy,
                                             ctx.entityDz))
            return false;
        // villager predicate: reuse parentTypeB slot for the cured villager.
        if (!cond.villagerEntity.any &&
            !cond.villagerEntity.matches(ctx.parentTypeB))
            return false;
        return true;
    }
    if (triggerName == "bred_animals") {
        // Java: (parent~A && partner~B) || (parent~B && partner~A);
        // 'child' tests the offspring.
        auto predType = [](const EntityPredicate& p, const std::string& t) {
            return p.any || p.matches(t);
        };
        const bool parents =
            (predType(cond.entity, ctx.parentTypeA) &&
             predType(cond.entityPartner, ctx.parentTypeB)) ||
            (predType(cond.entity, ctx.parentTypeB) &&
             predType(cond.entityPartner, ctx.parentTypeA));
        if (!parents) return false;
        return cond.entityChild.any || cond.entityChild.matches(ctx.childType);
    }

    // ---- victims (channeled_lightning / killed_by_crossbow) ----
    if (triggerName == "channeled_lightning") {
        // Every victim predicate needs >=1 matching victim (no
        // distinctness requirement — Java ChanneledLightningCriterion).
        for (const auto& pred : cond.victims) {
            bool found = false;
            for (const auto& victimType : ctx.victimTypes) {
                if (pred.matches(victimType)) { found = true; break; }
            }
            if (!found) return false;
        }
        return true;
    }
    if (triggerName == "killed_by_crossbow") {
        if (cond.uniqueEntityTypesMin > 0) {
            if (ctx.uniqueEntityTypes < cond.uniqueEntityTypesMin ||
                ctx.victimCount < cond.uniqueEntityTypesMin)
                return false;
        }
        if (cond.victims.empty()) return true;
        // Java removes each matched victim — predicates must match
        // DISTINCT killed entities.
        std::vector<std::string> pool = ctx.victimTypes;
        for (const auto& pred : cond.victims) {
            auto it = std::find_if(pool.begin(), pool.end(),
                                   [&](const std::string& t) {
                                       return pred.matches(t);
                                   });
            if (it == pool.end()) return false;
            pool.erase(it);
        }
        return true;
    }

    // ---- distance triggers ----
    // Java DistancePredicate: x/y/z = per-axis abs distance,
    // horizontal = sqrt(dx^2+dz^2), absolute = sqrt(dx^2+dy^2+dz^2).
    if (triggerName == "levitation") {
        if (cond.distanceYMin >= 0 && ctx.distanceY < cond.distanceYMin)
            return false;
        if (cond.distanceMin >= 0 && ctx.distance < cond.distanceMin)
            return false;
        if (cond.distanceHorizontalMin >= 0 &&
            ctx.distanceHorizontal < cond.distanceHorizontalMin)
            return false;
        return true;
    }
    if (triggerName == "nether_travel") {
        if (cond.distanceHorizontalMin >= 0 &&
            ctx.distanceHorizontal < cond.distanceHorizontalMin)
            return false;
        if (cond.distanceMin >= 0 && ctx.distance < cond.distanceMin)
            return false;
        return true;
    }

    // ---- beacon ----
    if (triggerName == "construct_beacon") {
        if (cond.hasBeaconLevel) {
            if (cond.beaconLevelMin >= 0 &&
                ctx.beaconLevel < cond.beaconLevelMin)
                return false;
            if (cond.beaconLevelMax >= 0 &&
                ctx.beaconLevel > cond.beaconLevelMax)
                return false;
        }
        return true;
    }

    // ---- no-condition triggers ----
    // villager_trade handled above; slept_in_bed, hero_of_the_village,
    // brewed_potion, impossible, cured_zombie_villager (empty conds).
    return true;
}

void PlayerAdvancements::sendUpdate(
    ::server::network::ServerPlayNetworkHandler& handler) {
    if (!dirty_ && visibilityUpdates_.empty() && progressUpdates_.empty())
        return;

    ::network::packet::s2c::play::AdvancementsS2CPacket packet;
    packet.clearCurrent = dirty_;

    // Progress map: full AdvancementProgress for each updated+visible def.
    std::unordered_set<std::string> progressSent;
    for (const auto& id : progressUpdates_) {
        if (!visible_.count(id)) continue;
        const AdvancementDef* def = AdvancementManager::find(id);
        if (!def) continue;
        const Progress* p = findProgress(*def);
        if (!p) continue;
        std::vector<std::pair<std::string,
            ::network::packet::s2c::play::AdvancementCriterionProgress>> entries;
        for (const auto& crit : def->criteria) {
            const auto it = p->criteria.find(crit.name);
            ::network::packet::s2c::play::AdvancementCriterionProgress prog;
            if (it != p->criteria.end() && it->second.first) {
                prog.obtained = true;
                prog.obtainedAt = it->second.second;
            }
            entries.emplace_back(crit.name, prog);
        }
        packet.progress.emplace_back(id, std::move(entries));
        progressSent.insert(id);
    }

    for (const auto& id : visibilityUpdates_) {
        if (visible_.count(id)) {
            const AdvancementDef* def = AdvancementManager::find(id);
            if (!def) continue;
            ::network::packet::s2c::play::AdvancementDefinition out;
            out.parentId = def->parentId;
            out.hasDisplay = def->hasDisplay;
            out.display = def->display;
            for (const auto& crit : def->criteria) out.criteria.push_back(crit.name);
            out.requirements = def->requirements;
            packet.toAdd.emplace_back(id, std::move(out));
        } else {
            packet.toRemove.push_back(id);
        }
    }

    if (dirty_ || !packet.progress.empty() || !packet.toAdd.empty() ||
        !packet.toRemove.empty()) {
        handler.sendPacket(
            std::make_shared<::network::packet::s2c::play::AdvancementsS2CPacket>(
                packet));
        visibilityUpdates_.clear();
        progressUpdates_.clear();
    }
    dirty_ = false;
}

void PlayerAdvancements::setDisplayTab(
    const AdvancementDef* tab,
    ::server::network::ServerPlayNetworkHandler& handler) {
    // Java: only root advancements with a display can be tabs.
    const AdvancementDef* next =
        (tab && tab->parent == nullptr && tab->hasDisplay) ? tab : nullptr;
    if (next == currentDisplayTab_) return;
    currentDisplayTab_ = next;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::SelectAdvancementTabS2CPacket>();
    packet->hasTab = next != nullptr;
    packet->tabId = next ? next->id : std::string();
    handler.sendPacket(packet);
}

void PlayerAdvancements::onTabPacket(
    bool openedTab, const std::string& tabId,
    ::server::network::ServerPlayNetworkHandler& handler) {
    // Java onAdvancementTab only handles OPENED_TAB (looking up the
    // advancement and setDisplayTab); CLOSED_SCREEN does nothing server-side.
    if (!openedTab) return;
    const AdvancementDef* def = AdvancementManager::find(tabId);
    if (def) setDisplayTab(def, handler);
}

bool PlayerAdvancements::isDone(const std::string& advancementId) const {
    const auto it = progress_.find(advancementId);
    return it != progress_.end() && it->second.done;
}

std::optional<bool> PlayerAdvancements::criterionObtained(
    const std::string& advancementId, const std::string& criterion) const {
    const AdvancementDef* def = AdvancementManager::find(advancementId);
    if (!def) return std::nullopt;
    const Progress* p = findProgress(*def);
    if (!p) return std::nullopt;
    const auto it = p->criteria.find(criterion);
    if (it == p->criteria.end()) return std::nullopt;
    return it->second.first;
}

float PlayerAdvancements::progressFraction(
    const std::string& advancementId) const {
    const AdvancementDef* def = AdvancementManager::find(advancementId);
    const auto it = progress_.find(advancementId);
    if (!def || it == progress_.end()) return 0.0f;
    if (def->requirements.empty()) return 0.0f;
    int met = 0;
    for (const auto& row : def->requirements) {
        for (const auto& name : row) {
            const auto cit = it->second.criteria.find(name);
            if (cit != it->second.criteria.end() && cit->second.first) {
                ++met;
                break;
            }
        }
    }
    return static_cast<float>(met) / def->requirements.size();
}

bool PlayerAdvancements::isVisible(const std::string& advancementId) const {
    return visible_.count(advancementId) != 0;
}

} // namespace server::advancement
