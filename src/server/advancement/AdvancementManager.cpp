#include "server/advancement/AdvancementManager.h"

#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "util/Logger.h"
#include "world/RecipeManager.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <unordered_set>

namespace server::advancement {
namespace {

std::unordered_map<std::string, AdvancementDef> g_advancements;
std::vector<const AdvancementDef*> g_order;
std::unordered_map<std::string,
    std::vector<std::pair<const AdvancementDef*, const AdvancementCriterion*>>>
    g_byTrigger;
// Entity-type tag members: "#minecraft:raiders" -> {"evoker", ...}
std::unordered_map<std::string, std::vector<std::string>> g_entityTags;

std::string normalizeName(const std::string& name) {
    if (name.rfind("minecraft:", 0) == 0) return name.substr(10);
    return name;
}

std::string normalizeId(const std::string& name) {
    return name.rfind("minecraft:", 0) == 0 ? name : "minecraft:" + name;
}

int itemIdFor(const std::string& name) {
    if (const auto* def = inventory::ItemRegistry::byIdentifier(name))
        return def->id;
    if (const auto* def = inventory::ItemRegistry::byIdentifier(
            normalizeId(name)))
        return def->id;
    return -1;
}

int blockIdFor(const std::string& name) {
    const auto* entry = block::Blocks::registry().get(normalizeId(name));
    return entry ? static_cast<int>(entry->rawId) : -1;
}

void loadEntityTags(const std::filesystem::path& dataRoot) {
    const auto dir = dataRoot / "tags" / "entity_types";
    if (!std::filesystem::is_directory(dir)) return;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json")
            continue;
        auto rel = std::filesystem::relative(entry.path(), dir);
        rel.replace_extension();
        const std::string key = "#minecraft:" + rel.generic_string();
        std::ifstream in(entry.path());
        if (!in) continue;
        std::ostringstream ss;
        ss << in.rdbuf();
        try {
            const auto json = Texts::JsonValue::parse(ss.str());
            if (!json.isObject() || !json.contains("values") ||
                !json.at("values").isArray())
                continue;
            auto& members = g_entityTags[key];
            for (const auto& v : json.at("values").asArray()) {
                if (!v.isString()) continue;
                std::string m = v.asString();
                if (!m.empty() && m.front() == '#') {
                    // Nested tag reference — expand eagerly (order of
                    // directory iteration doesn't matter since we resolve
                    // after collecting; store the marker for a second pass).
                    members.push_back(m);
                } else {
                    members.push_back(normalizeName(m));
                }
            }
        } catch (...) {}
    }
    // Resolve nested "#tag" references now that all tags are loaded.
    for (auto& [key, members] : g_entityTags) {
        std::vector<std::string> resolved;
        std::unordered_set<std::string> seen;
        for (const auto& m : members) {
            if (!m.empty() && m.front() == '#') {
                const auto it = g_entityTags.find(m);
                if (it != g_entityTags.end()) {
                    for (const auto& nested : it->second)
                        if (seen.insert(nested).second) resolved.push_back(nested);
                }
            } else if (seen.insert(m).second) {
                resolved.push_back(m);
            }
        }
        members = std::move(resolved);
    }
}

// Java DistancePredicate: {x|y|z|horizontal|absolute:{min,max}} —
// lower bounds only (the datapack never uses upper bounds).
void parseDistance(const Texts::JsonValue& json, EntityPredicate& pred) {
    if (!json.isObject()) return;
    for (const char* axis : {"x", "y", "z", "horizontal", "absolute"}) {
        if (!json.contains(axis)) continue;
        const auto& a = json.at(axis);
        if (!a.isObject() || !a.contains("min") || !a.at("min").isNumber())
            continue;
        const double minV = a.at("min").asNumber();
        pred.hasDistance = true;
        if (std::string(axis) == "x") pred.distanceXMin = minV;
        else if (std::string(axis) == "y") pred.distanceYMin = minV;
        else if (std::string(axis) == "z") pred.distanceZMin = minV;
        else if (std::string(axis) == "horizontal")
            pred.distanceHorizontalMin = minV;
        else pred.distanceAbsoluteMin = minV;
    }
}

} // namespace

bool EntityPredicate::matches(const std::string& entityTypeId) const {
    // No 'type' constraint = EntityTypePredicate.ANY (a catType- or
    // location-only predicate still matches every type).
    if (type.empty() && !isTag) return true;
    if (any) return true;
    const std::string normalized = normalizeName(entityTypeId);
    if (!isTag) return normalized == type;
    if (!tagMembers.empty()) {
        return std::find(tagMembers.begin(), tagMembers.end(), normalized) !=
               tagMembers.end();
    }
    const auto it = g_entityTags.find("#minecraft:" + type);
    if (it == g_entityTags.end()) return normalized == type;
    return std::find(it->second.begin(), it->second.end(), normalized) !=
           it->second.end();
}

bool EntityPredicate::matchesWithDistance(const std::string& entityTypeId,
                                          double dx, double dy,
                                          double dz) const {
    if (!matches(entityTypeId)) return false;
    if (!hasDistance) return true;
    if (distanceXMin >= 0 && std::abs(dx) < distanceXMin) return false;
    if (distanceYMin >= 0 && std::abs(dy) < distanceYMin) return false;
    if (distanceZMin >= 0 && std::abs(dz) < distanceZMin) return false;
    if (distanceHorizontalMin >= 0) {
        const double h = std::sqrt(dx * dx + dz * dz);
        if (h < distanceHorizontalMin) return false;
    }
    if (distanceAbsoluteMin >= 0) {
        const double a = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (a < distanceAbsoluteMin) return false;
    }
    return true;
}

bool EntityPredicate::matchesEntity(const std::string& entityTypeId,
                                    const std::string& entityDimension,
                                    const std::string& catTexture,
                                    double dx, double dy,
                                    double dz) const {
    if (!matchesWithDistance(entityTypeId, dx, dy, dz)) return false;
    if (!locationDimension.empty()) {
        // Java DimensionType ids: "minecraft:overworld" etc.
        if (entityDimension != locationDimension &&
            !(locationDimension == "overworld" &&
              entityDimension == "minecraft:overworld") &&
            !(locationDimension == "the_nether" &&
              entityDimension == "minecraft:the_nether") &&
            !(locationDimension == "the_end" &&
              entityDimension == "minecraft:the_end"))
            return false;
    }
    if (!catType.empty()) {
        if (catTexture != catType) return false;
    }
    if (hasEquipment) return false; // no mob-equipment tracking
    return true;
}

void AdvancementManager::initialize(const std::filesystem::path& assetRoot) {
    g_advancements.clear();
    g_order.clear();
    g_byTrigger.clear();
    g_entityTags.clear();

    // Same candidate layout as RecipeManager::ensureLoaded.
    const auto root =
        assetRoot.empty() ? std::filesystem::path("assets") : assetRoot;
    for (const auto& dataBase : {
             root.parent_path() / "data" / "minecraft",
             root / "data" / "minecraft"}) {
        if (!std::filesystem::is_directory(dataBase)) continue;
        loadEntityTags(dataBase);
        loadDirectory(dataBase / "advancements", "minecraft:");
    }

    // Second pass: resolve parent/children links (Java's
    // AdvancementManager.load loop — parents may load after children).
    for (auto& [id, def] : g_advancements) {
        if (def.parentId.empty()) continue;
        const auto it = g_advancements.find(def.parentId);
        if (it == g_advancements.end()) {
            ::util::Logger::warn("Advancement", "advancement " + id +
                " has missing parent " + def.parentId);
            continue;
        }
        def.parent = &it->second;
        it->second.children.push_back(&def);
    }
    g_order.clear();
    g_order.reserve(g_advancements.size());
    for (auto& [id, def] : g_advancements) g_order.push_back(&def);
    std::sort(g_order.begin(), g_order.end(),
              [](const AdvancementDef* a, const AdvancementDef* b) {
                  return a->id < b->id;
              });

    // Per-trigger criterion index (Java: each criterion registers a
    // listener for its trigger — we precompute the same grouping).
    g_byTrigger.clear();
    for (const AdvancementDef* def : g_order) {
        for (const AdvancementCriterion& crit : def->criteria) {
            g_byTrigger[crit.conditions.trigger].emplace_back(def, &crit);
        }
    }
    ::util::Logger::info("Advancement",
        "Loaded " + std::to_string(g_advancements.size()) + " advancements");
}

void AdvancementManager::loadDirectory(const std::filesystem::path& dir,
                                       const std::string& namespacePrefix) {
    if (!std::filesystem::is_directory(dir)) return;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json")
            continue;
        auto rel = std::filesystem::relative(entry.path(), dir);
        rel.replace_extension();
        std::string id = namespacePrefix + rel.generic_string();
        std::ifstream in(entry.path());
        if (!in) continue;
        std::ostringstream ss;
        ss << in.rdbuf();
        try {
            auto def = parse(id, Texts::JsonValue::parse(ss.str()));
            g_advancements.emplace(id, std::move(def));
        } catch (const std::exception& e) {
            ::util::Logger::error("Advancement",
                "failed to parse " + id + ": " + e.what());
        }
    }
}

ItemPredicate AdvancementManager::parseItemPredicate(const Texts::JsonValue& json) {
    ItemPredicate pred;
    if (!json.isObject()) return pred;
    if (json.contains("item") && json.at("item").isString()) {
        const std::string name = json.at("item").asString();
        if (!name.empty() && name.front() == '#') {
            pred.tagItemIds =
                ::world::RecipeManager::itemTagMembers(name.substr(1));
        } else {
            pred.itemId = itemIdFor(name);
        }
    }
    // Java ItemPredicate "tag" key (1.14 datapack form).
    if (json.contains("tag") && json.at("tag").isString()) {
        const auto& members =
            ::world::RecipeManager::itemTagMembers(json.at("tag").asString());
        pred.tagItemIds.insert(pred.tagItemIds.end(),
                               members.begin(), members.end());
    }
    if (json.contains("count")) {
        const auto& count = json.at("count");
        if (count.isNumber()) {
            pred.minCount = static_cast<int>(count.asNumber());
            pred.hasMinCount = true;
        } else if (count.isObject()) {
            if (count.contains("min") && count.at("min").isNumber()) {
                pred.minCount = static_cast<int>(count.at("min").asNumber());
                pred.hasMinCount = true;
            }
        }
    }
    return pred;
}

EntityPredicate AdvancementManager::parseEntityPredicate(const Texts::JsonValue& json) {
    EntityPredicate pred;
    if (!json.isObject()) return pred;
    if (json.contains("type") && json.at("type").isString()) {
        const std::string name = json.at("type").asString();
        pred.any = false;
        if (!name.empty() && name.front() == '#') {
            pred.isTag = true;
            pred.type = normalizeName(name.substr(1));
            const auto it = g_entityTags.find(name);
            if (it != g_entityTags.end()) pred.tagMembers = it->second;
        } else {
            pred.type = normalizeName(name);
        }
    }
    if (json.contains("distance"))
        parseDistance(json.at("distance"), pred);
    // Java EntityPredicate.location — only 'dimension' is used by the
    // datapack (uneasy_alliance: ghast killed while in the overworld).
    if (json.contains("location") && json.at("location").isObject()) {
        const auto& loc = json.at("location");
        if (loc.contains("dimension") && loc.at("dimension").isString()) {
            pred.locationDimension =
                normalizeName(loc.at("dimension").asString());
            pred.any = false;
        }
    }
    if (json.contains("catType") && json.at("catType").isString()) {
        pred.catType = json.at("catType").asString();
        pred.any = false;
    }
    if (json.contains("equipment")) {
        pred.hasEquipment = true;
        pred.any = false;
    }
    // Other Java sub-predicates (effects/nbt/flags/team) never appear in
    // the datapack — ignored like Java's EntityPredicate.ANY fields.
    return pred;
}

// 'killing_blow' is a DamageSourcePredicate (flat); 'damage' is a
// DamagePredicate wrapping it under "type" plus 'blocked' and
// 'source_entity' at the top level.
void AdvancementManager::parseDamageLike(const Texts::JsonValue& json,
                                         AdvancementConditions& cond) {
    if (!json.isObject()) return;
    const Texts::JsonValue* src = &json;
    if (json.contains("type") && json.at("type").isObject())
        src = &json.at("type");
    if (src->contains("is_projectile") && (*src).at("is_projectile").isBool()) {
        cond.projectile = (*src).at("is_projectile").asBool();
        cond.hasProjectile = true;
    }
    if (src->contains("direct_entity"))
        cond.directEntity =
            parseEntityPredicate((*src).at("direct_entity"));
    if (src->contains("source_entity")) {
        const auto attacker =
            parseEntityPredicate((*src).at("source_entity"));
        if (!attacker.any) cond.damageAttacker = attacker;
    }
    if (json.contains("blocked") && json.at("blocked").isBool()) {
        cond.damageBlocked = json.at("blocked").asBool();
        cond.hasDamageBlocked = true;
    }
    // DamagePredicate.source_entity — attacker entity predicate.
    if (json.contains("source_entity") && json.at("source_entity").isObject()) {
        const auto attacker = parseEntityPredicate(json.at("source_entity"));
        if (!attacker.any) cond.damageAttacker = attacker;
    }
}

AdvancementConditions AdvancementManager::parseConditions(const Texts::JsonValue& json) {
    AdvancementConditions cond;
    if (!json.isObject()) return cond;
    // Criterion object: {"trigger": "...", "conditions": {...}} — all
    // condition fields live under "conditions".
    if (json.contains("trigger") && json.at("trigger").isString()) {
        cond.trigger = json.at("trigger").asString();
        // JSONs carry "minecraft:inventory_changed"; call sites use the
        // bare name — normalize like Java's Identifier.getPath matching.
        constexpr std::string_view kPrefix = "minecraft:";
        if (cond.trigger.compare(0, kPrefix.size(), kPrefix) == 0)
            cond.trigger.erase(0, kPrefix.size());
    }
    Texts::JsonValue conds;
    if (json.contains("conditions") && json.at("conditions").isObject())
        conds = json.at("conditions");
    const bool have = conds.isObject();
    auto has = [&](const char* k) { return have && conds.contains(k); };
    auto at = [&](const char* k) -> const Texts::JsonValue& { return conds.at(k); };

    // ---- item predicates ----
    if (has("items") && at("items").isArray()) {
        for (const auto& entry : at("items").asArray())
            cond.itemPreds.push_back(parseItemPredicate(entry));
    }
    if (has("item")) {
        cond.itemPreds.push_back(parseItemPredicate(at("item")));
    }
    if (has("slots") && at("slots").isObject()) {
        const auto& slots = at("slots");
        if (slots.contains("occupied")) {
            const auto& occ = slots.at("occupied");
            if (occ.isNumber()) cond.slotsOccupiedMin = static_cast<int>(occ.asNumber());
            else if (occ.isObject() && occ.contains("min") &&
                     occ.at("min").isNumber())
                cond.slotsOccupiedMin = static_cast<int>(occ.at("min").asNumber());
        }
    }

    // ---- entity predicates ----
    if (has("entity"))
        cond.entity = parseEntityPredicate(at("entity"));
    // bred_animals: 'parent'/'partner'/'child' entity predicates.
    if (has("parent"))
        cond.entity = parseEntityPredicate(at("parent"));
    if (has("partner"))
        cond.entityPartner = parseEntityPredicate(at("partner"));
    if (has("child"))
        cond.entityChild = parseEntityPredicate(at("child"));
    if (has("zombie"))
        cond.zombieEntity = parseEntityPredicate(at("zombie"));
    if (has("villager"))
        cond.villagerEntity = parseEntityPredicate(at("villager"));
    if (has("victims") && at("victims").isArray()) {
        for (const auto& v : at("victims").asArray())
            cond.victims.push_back(parseEntityPredicate(v));
    }
    if (has("killing_blow"))
        parseDamageLike(at("killing_blow"), cond);
    if (has("damage"))
        parseDamageLike(at("damage"), cond);

    // ---- blocks ----
    if (has("block") || has("blocks")) {
        const Texts::JsonValue* src = nullptr;
        if (has("block")) src = &at("block");
        else src = &at("blocks");
        std::vector<std::string> names;
        if (src->isString()) names.push_back(src->asString());
        else if (src->isArray()) {
            for (const auto& e : src->asArray())
                if (e.isString()) names.push_back(e.asString());
        } else if (src->isObject() && src->contains("Name") &&
                   (*src).at("Name").isString()) {
            names.push_back((*src).at("Name").asString());
        }
        for (const auto& name : names) {
            const int id = blockIdFor(name);
            if (id >= 0) cond.blockIds.push_back(id);
        }
    }

    // ---- biomes ----
    if (has("biome")) {
        const auto& b = at("biome");
        if (b.isString()) cond.biomes.push_back(normalizeName(b.asString()));
        else if (b.isArray()) {
            for (const auto& e : b.asArray())
                if (e.isString()) cond.biomes.push_back(normalizeName(e.asString()));
        }
    }

    // ---- dimension ----
    if (has("to") && at("to").isString())
        cond.toDimension = normalizeName(at("to").asString());

    // ---- recipe ----
    if (has("recipe") && at("recipe").isString())
        cond.recipe = normalizeId(at("recipe").asString());

    // ---- effects (EntityEffectPredicate: map of effect -> {amplifier,
    // duration}; the datapack only uses empty objects = presence check) ----
    if (has("effects") && at("effects").isObject()) {
        for (const auto& [effectId, pred] : at("effects").asObject())
            cond.effects.push_back(normalizeName(effectId));
    }

    // ---- feature (structure) ----
    if (has("feature") && at("feature").isString())
        cond.feature = at("feature").asString();

    // ---- distance (DistancePredicate: {x|y|horizontal|absolute:{min}}) ----
    if (has("distance") && at("distance").isObject()) {
        const auto& d = at("distance");
        for (const char* axis : {"x", "y", "horizontal", "absolute"}) {
            if (!d.contains(axis)) continue;
            const auto& a = d.at(axis);
            if (!a.isObject() || !a.contains("min") || !a.at("min").isNumber())
                continue;
            const double minV = a.at("min").asNumber();
            if (std::string(axis) == "y") cond.distanceYMin = minV;
            else if (std::string(axis) == "horizontal")
                cond.distanceHorizontalMin = minV;
            else if (std::string(axis) == "absolute")
                cond.distanceMin = minV;
            else cond.distanceMin = minV; // 'x' reused as generic min
        }
    }

    // ---- beacon level / enchant levels / durability: IntRange ----
    // Java NumberRange.IntRange.fromJson: bare number = exact, object =
    // {min,max}.
    auto intRange = [](const Texts::JsonValue& v, int& lo, int& hi) {
        if (v.isNumber()) {
            lo = hi = static_cast<int>(v.asNumber());
        } else if (v.isObject()) {
            if (v.contains("min") && v.at("min").isNumber())
                lo = static_cast<int>(v.at("min").asNumber());
            if (v.contains("max") && v.at("max").isNumber())
                hi = static_cast<int>(v.at("max").asNumber());
        }
    };
    if (has("level")) {
        int lo = -1, hi = -1;
        intRange(at("level"), lo, hi);
        cond.beaconLevelMin = lo;
        cond.beaconLevelMax = hi;
        cond.hasBeaconLevel = lo >= 0 || hi >= 0;
    }
    if (has("levels")) {
        intRange(at("levels"), cond.levelsMin, cond.levelsMax);
    }
    if (has("durability")) {
        intRange(at("durability"), cond.durabilityMin, cond.durabilityMax);
    }

    // ---- unique_entity_types (killed_by_crossbow) ----
    if (has("unique_entity_types") &&
        at("unique_entity_types").isNumber())
        cond.uniqueEntityTypesMin =
            static_cast<int>(at("unique_entity_types").asNumber());

    return cond;
}

AdvancementDef AdvancementManager::parse(const std::string& id,
                                         const Texts::JsonValue& json) {
    AdvancementDef def;
    def.id = id;
    const auto colon = id.find(':');
    const std::size_t tabStart = colon == std::string::npos ? 0 : colon + 1;
    const std::size_t tabEnd = id.find('/', tabStart);
    def.tab = id.substr(tabStart, tabEnd == std::string::npos
                                  ? std::string::npos : tabEnd - tabStart);

    if (!json.isObject()) return def;

    if (json.contains("parent") && json.at("parent").isString())
        def.parentId = normalizeId(json.at("parent").asString());

    // ---- display ----
    if (json.contains("display") && json.at("display").isObject()) {
        const auto& d = json.at("display");
        def.hasDisplay = true;
        auto& disp = def.display;
        if (d.contains("title")) disp.titleJson = d.at("title").dump();
        if (d.contains("description"))
            disp.descriptionJson = d.at("description").dump();
        if (d.contains("icon") && d.at("icon").isObject()) {
            const auto& icon = d.at("icon");
            if (icon.contains("item") && icon.at("item").isString()) {
                const int itemId = itemIdFor(icon.at("item").asString());
                if (itemId > 0) {
                    disp.icon.item = itemId;
                    disp.icon.count = 1;
                }
            }
        }
        if (d.contains("frame") && d.at("frame").isString()) {
            const std::string frame = d.at("frame").asString();
            // Java AdvancementFrame ordinals: TASK=0, CHALLENGE=1, GOAL=2
            // (AdvancementsScreen uses frame*26 as the texture V offset).
            disp.frame = frame == "challenge" ? 1 : frame == "goal" ? 2 : 0;
        }
        disp.showToast = !d.contains("show_toast") ||
                         (d.at("show_toast").isBool() && d.at("show_toast").asBool());
        if (d.contains("hidden") && d.at("hidden").isBool())
            disp.hidden = d.at("hidden").asBool();
        if (d.contains("background") && d.at("background").isString()) {
            disp.hasBackground = true;
            disp.background = d.at("background").asString();
        }
        // announce_to_chat is honored client-side by the toast/chat path;
        // x/y are computed by the client's tree layout (Java
        // AdvancementPositioner), so packet fields stay 0.
    }

    // ---- criteria ----
    if (json.contains("criteria") && json.at("criteria").isObject()) {
        for (const auto& [name, critJson] : json.at("criteria").asObject()) {
            if (!critJson.isObject()) continue;
            AdvancementCriterion crit;
            crit.name = name;
            crit.conditions = parseConditions(critJson);
            def.criterionIndex[name] = def.criteria.size();
            def.criteria.push_back(std::move(crit));
        }
    }

    // ---- requirements ----
    // Absent -> CriteriaMerger.AND: every criterion its own row.
    if (json.contains("requirements") && json.at("requirements").isArray()) {
        for (const auto& rowJson : json.at("requirements").asArray()) {
            if (!rowJson.isArray()) continue;
            std::vector<std::string> row;
            for (const auto& c : rowJson.asArray())
                if (c.isString()) row.push_back(c.asString());
            def.requirements.push_back(std::move(row));
        }
    } else {
        std::vector<std::string> names;
        for (const auto& crit : def.criteria) names.push_back(crit.name);
        std::sort(names.begin(), names.end());
        for (const auto& n : names) def.requirements.push_back({n});
    }

    // ---- rewards ----
    if (json.contains("rewards") && json.at("rewards").isObject()) {
        const auto& r = json.at("rewards");
        if (r.contains("experience") && r.at("experience").isNumber())
            def.rewardExperience = static_cast<int>(r.at("experience").asNumber());
        for (const char* key : {"recipes", "loot"}) {
            if (!r.contains(key) || !r.at(key).isArray()) continue;
            for (const auto& e : r.at(key).asArray()) {
                if (!e.isString()) continue;
                if (std::string(key) == "recipes")
                    def.rewardRecipes.push_back(normalizeId(e.asString()));
                else
                    def.rewardLoot.push_back(normalizeId(e.asString()));
            }
        }
    }

    return def;
}

const std::unordered_map<std::string, AdvancementDef>& AdvancementManager::all() {
    return g_advancements;
}

const AdvancementDef* AdvancementManager::find(const std::string& id) {
    const auto it = g_advancements.find(id);
    return it == g_advancements.end() ? nullptr : &it->second;
}

const std::vector<const AdvancementDef*>& AdvancementManager::ordered() {
    return g_order;
}

const std::vector<std::pair<const AdvancementDef*,
                           const AdvancementCriterion*>>&
AdvancementManager::criteriaForTrigger(const std::string& trigger) {
    static const std::vector<
        std::pair<const AdvancementDef*, const AdvancementCriterion*>> empty;
    const auto it = g_byTrigger.find(trigger);
    return it == g_byTrigger.end() ? empty : it->second;
}

} // namespace server::advancement
