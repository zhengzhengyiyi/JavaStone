// Potion registry + PotionBrewing recipes for JavaStone.
//
// potionType strings mirror Java's Potion registry names
// ("minecraft:swiftness", "minecraft:strong_healing", ...). Durations and
// amplifiers follow Java 1.14.4 PotionBrewing/Potion values; instant
// potions (healing/harming) carry INSTANT_* effects.

#include "item/PotionBrewing.h"
#include "inventory/ItemRegistry.h"

#include <unordered_map>

namespace item {
namespace {

using G = PotionEffectGrant;
using Id = effect::Id;

// Java potion registry. Key = "minecraft:<potion>" NBT Potion value.
const std::unordered_map<std::string, std::vector<G>>& potionTable() {
    static const std::unordered_map<std::string, std::vector<G>> table = {
        // ---- Invisibility / Night Vision ----
        {"minecraft:night_vision",       {{Id::NIGHT_VISION, 0, 3600}}},
        {"minecraft:long_night_vision",  {{Id::NIGHT_VISION, 0, 9600}}},
        {"minecraft:invisibility",       {{Id::INVISIBILITY, 0, 3600}}},
        {"minecraft:long_invisibility",  {{Id::INVISIBILITY, 0, 9600}}},
        // ---- Leaping (Jump Boost) ----
        {"minecraft:leaping",            {{Id::JUMP_BOOST, 0, 1800}}},
        {"minecraft:strong_leaping",     {{Id::JUMP_BOOST, 1, 1800}}},
        {"minecraft:long_leaping",       {{Id::JUMP_BOOST, 0, 4800}}},
        // ---- Fire Resistance ----
        {"minecraft:fire_resistance",    {{Id::FIRE_RESISTANCE, 0, 3600}}},
        {"minecraft:long_fire_resistance",{{Id::FIRE_RESISTANCE, 0, 9600}}},
        // ---- Swiftness (Speed) ----
        {"minecraft:swiftness",          {{Id::SPEED, 0, 3600}}},
        {"minecraft:strong_swiftness",   {{Id::SPEED, 1, 3600}}},
        {"minecraft:long_swiftness",     {{Id::SPEED, 0, 9600}}},
        // ---- Slowness ----
        {"minecraft:slowness",           {{Id::SLOWNESS, 0, 1800}}},
        {"minecraft:long_slowness",      {{Id::SLOWNESS, 0, 4800}}},
        {"minecraft:strong_slowness",    {{Id::SLOWNESS, 2, 1800}}},
        // ---- Turtle Master (Resistance + Slowness) ----
        {"minecraft:turtle_master", {
            {Id::RESISTANCE, 2, 600}, {Id::SLOWNESS, 3, 600}}},
        {"minecraft:long_turtle_master", {
            {Id::RESISTANCE, 2, 1200}, {Id::SLOWNESS, 3, 1200}}},
        {"minecraft:strong_turtle_master", {
            {Id::RESISTANCE, 3, 600}, {Id::SLOWNESS, 4, 600}}},
        // ---- Water Breathing ----
        {"minecraft:water_breathing",    {{Id::WATER_BREATHING, 0, 3600}}},
        {"minecraft:long_water_breathing",{{Id::WATER_BREATHING, 0, 9600}}},
        // ---- Healing / Harming (instant) ----
        {"minecraft:healing",            {{Id::INSTANT_HEALTH, 0, 1}}},
        {"minecraft:strong_healing",     {{Id::INSTANT_HEALTH, 1, 1}}},
        {"minecraft:harming",            {{Id::INSTANT_DAMAGE, 0, 1}}},
        {"minecraft:strong_harming",     {{Id::INSTANT_DAMAGE, 1, 1}}},
        // ---- Poison ----
        {"minecraft:poison",             {{Id::POISON, 0, 900}}},
        {"minecraft:strong_poison",      {{Id::POISON, 1, 432}}},
        {"minecraft:long_poison",        {{Id::POISON, 0, 1800}}},
        // ---- Regeneration ----
        {"minecraft:regeneration",       {{Id::REGENERATION, 0, 900}}},
        {"minecraft:strong_regeneration",{{Id::REGENERATION, 1, 450}}},
        {"minecraft:long_regeneration",  {{Id::REGENERATION, 0, 1800}}},
        // ---- Strength ----
        {"minecraft:strength",           {{Id::STRENGTH, 0, 3600}}},
        {"minecraft:strong_strength",    {{Id::STRENGTH, 1, 3600}}},
        {"minecraft:long_strength",      {{Id::STRENGTH, 0, 9600}}},
        // ---- Weakness ----
        {"minecraft:weakness",           {{Id::WEAKNESS, 0, 1800}}},
        {"minecraft:long_weakness",      {{Id::WEAKNESS, 0, 4800}}},
        // ---- Luck ----
        {"minecraft:luck",               {{Id::LUCK, 0, 6000}}},
        // ---- Slow Falling ----
        {"minecraft:slow_falling",       {{Id::SLOW_FALLING, 0, 1800}}},
        {"minecraft:long_slow_falling",  {{Id::SLOW_FALLING, 0, 4800}}},
    };
    return table;
}

// Display names for potion types (Java Potion.getName prefix "effect.").
const std::unordered_map<std::string, const char*>& potionNames() {
    static const std::unordered_map<std::string, const char*> names = {
        {"minecraft:night_vision", "Night Vision"},
        {"minecraft:long_night_vision", "Night Vision"},
        {"minecraft:invisibility", "Invisibility"},
        {"minecraft:long_invisibility", "Invisibility"},
        {"minecraft:leaping", "Leaping"},
        {"minecraft:strong_leaping", "Leaping"},
        {"minecraft:long_leaping", "Leaping"},
        {"minecraft:fire_resistance", "Fire Resistance"},
        {"minecraft:long_fire_resistance", "Fire Resistance"},
        {"minecraft:swiftness", "Swiftness"},
        {"minecraft:strong_swiftness", "Swiftness"},
        {"minecraft:long_swiftness", "Swiftness"},
        {"minecraft:slowness", "Slowness"},
        {"minecraft:long_slowness", "Slowness"},
        {"minecraft:strong_slowness", "Slowness"},
        {"minecraft:turtle_master", "Turtle Master"},
        {"minecraft:long_turtle_master", "Turtle Master"},
        {"minecraft:strong_turtle_master", "Turtle Master"},
        {"minecraft:water_breathing", "Water Breathing"},
        {"minecraft:long_water_breathing", "Water Breathing"},
        {"minecraft:healing", "Healing"},
        {"minecraft:strong_healing", "Healing"},
        {"minecraft:harming", "Harming"},
        {"minecraft:strong_harming", "Harming"},
        {"minecraft:poison", "Poison"},
        {"minecraft:strong_poison", "Poison"},
        {"minecraft:long_poison", "Poison"},
        {"minecraft:regeneration", "Regeneration"},
        {"minecraft:strong_regeneration", "Regeneration"},
        {"minecraft:long_regeneration", "Regeneration"},
        {"minecraft:strength", "Strength"},
        {"minecraft:strong_strength", "Strength"},
        {"minecraft:long_strength", "Strength"},
        {"minecraft:weakness", "Weakness"},
        {"minecraft:long_weakness", "Weakness"},
        {"minecraft:luck", "Luck"},
        {"minecraft:slow_falling", "Slow Falling"},
        {"minecraft:long_slow_falling", "Slow Falling"},
        {"minecraft:awkward", "Awkward"},
        {"minecraft:mundane", "Mundane"},
        {"minecraft:thick", "Thick"},
        {"minecraft:water", "Water"},
    };
    return names;
}

std::string itemIdentifier(int itemId) {
    const auto* def = inventory::ItemRegistry::byId(itemId);
    return def ? def->identifier : std::string();
}
int itemIdFor(const char* identifier) {
    const auto* def = inventory::ItemRegistry::byIdentifier(identifier);
    return def ? def->id : 0;
}

// Java PotionBrewing: base potion per awkward ingredient.
// ingredient identifier -> resulting potionType.
const std::unordered_map<std::string, const char*>& baseRecipes() {
    static const std::unordered_map<std::string, const char*> recipes = {
        {"minecraft:sugar", "minecraft:swiftness"},
        {"minecraft:glowstone_dust", "minecraft:strong_swiftness"},
        {"minecraft:fermented_spider_eye", "minecraft:weakness"},
        {"minecraft:spider_eye", "minecraft:poison"},
        {"minecraft:magma_cream", "minecraft:regeneration"},
        {"minecraft:blaze_powder", "minecraft:strength"},
        {"minecraft:rabbit_foot", "minecraft:leaping"},
        {"minecraft:pufferfish", "minecraft:water_breathing"},
        {"minecraft:golden_carrot", "minecraft:night_vision"},
        {"minecraft:turtle_shell", "minecraft:turtle_master"},
        {"minecraft:phantom_membrane", "minecraft:slow_falling"},
        {"minecraft:glistering_melon_slice", "minecraft:healing"},
    };
    return recipes;
}

// Modifier table: potionType prefix -> modifier ingredient -> new type.
// redstone extends duration (long_), glowstone strengthens (strong_).
const char* longVariant(const std::string& type) {
    static const std::unordered_map<std::string, const char*> m = {
        {"minecraft:swiftness", "minecraft:long_swiftness"},
        {"minecraft:slowness", "minecraft:long_slowness"},
        {"minecraft:leaping", "minecraft:long_leaping"},
        {"minecraft:fire_resistance", "minecraft:long_fire_resistance"},
        {"minecraft:water_breathing", "minecraft:long_water_breathing"},
        {"minecraft:night_vision", "minecraft:long_night_vision"},
        {"minecraft:invisibility", "minecraft:long_invisibility"},
        {"minecraft:poison", "minecraft:long_poison"},
        {"minecraft:regeneration", "minecraft:long_regeneration"},
        {"minecraft:strength", "minecraft:long_strength"},
        {"minecraft:weakness", "minecraft:long_weakness"},
        {"minecraft:turtle_master", "minecraft:long_turtle_master"},
        {"minecraft:slow_falling", "minecraft:long_slow_falling"},
    };
    auto it = m.find(type);
    return it == m.end() ? nullptr : it->second;
}
const char* strongVariant(const std::string& type) {
    static const std::unordered_map<std::string, const char*> m = {
        {"minecraft:swiftness", "minecraft:strong_swiftness"},
        {"minecraft:leaping", "minecraft:strong_leaping"},
        {"minecraft:slowness", "minecraft:strong_slowness"},
        {"minecraft:poison", "minecraft:strong_poison"},
        {"minecraft:regeneration", "minecraft:strong_regeneration"},
        {"minecraft:strength", "minecraft:strong_strength"},
        {"minecraft:healing", "minecraft:strong_healing"},
        {"minecraft:harming", "minecraft:strong_harming"},
        {"minecraft:turtle_master", "minecraft:strong_turtle_master"},
    };
    auto it = m.find(type);
    return it == m.end() ? nullptr : it->second;
}

} // namespace

const std::vector<PotionEffectGrant>& potionEffectsFor(
    const std::string& potionType) {
    static const std::vector<PotionEffectGrant> empty;
    auto it = potionTable().find(potionType);
    return it == potionTable().end() ? empty : it->second;
}

std::string potionTypeDisplayName(const std::string& potionType) {
    auto it = potionNames().find(potionType);
    return it == potionNames().end() ? std::string() : it->second;
}

std::optional<inventory::ItemStack> brewResult(
    const inventory::ItemStack& potion, const inventory::ItemStack& ingredient) {
    if (potion.isEmpty() || ingredient.isEmpty()) return std::nullopt;
    const std::string potId = itemIdentifier(potion.item);
    const std::string ingId = itemIdentifier(ingredient.item);
    // Only potion-family items brew.
    if (potId != "minecraft:potion" && potId != "minecraft:splash_potion" &&
        potId != "minecraft:lingering_potion")
        return std::nullopt;

    const std::string type = potion.potionType;
    const bool isWaterBottle = type.empty() || type == "minecraft:water";

    inventory::ItemStack out = potion;
    out.count = 1;

    // gunpowder -> splash_potion (any brewable type, not water).
    if (ingId == "minecraft:gunpowder" && potId != "minecraft:splash_potion" &&
        !isWaterBottle) {
        out.item = itemIdFor("minecraft:splash_potion");
        return out.item ? std::optional<inventory::ItemStack>(out)
                        : std::nullopt;
    }
    // dragon_breath -> lingering_potion.
    if (ingId == "minecraft:dragon_breath" &&
        potId != "minecraft:lingering_potion" && !isWaterBottle) {
        out.item = itemIdFor("minecraft:lingering_potion");
        return out.item ? std::optional<inventory::ItemStack>(out)
                        : std::nullopt;
    }
    // Only plain potion/splash inputs take further brewing (Java: splash
    // potions can't be re-brewed except into lingering via dragon breath,
    // handled above).
    if (potId != "minecraft:potion") return std::nullopt;

    // water_bottle + nether_wart -> awkward_potion.
    if (isWaterBottle) {
        if (ingId != "minecraft:nether_wart") return std::nullopt;
        out.potionType = "minecraft:awkward";
        return out;
    }

    // redstone -> long variant.
    if (ingId == "minecraft:redstone") {
        const char* next = longVariant(type);
        if (!next) return std::nullopt;
        out.potionType = next;
        return out;
    }
    // glowstone -> strong variant.
    if (ingId == "minecraft:glowstone_dust") {
        const char* next = strongVariant(type);
        if (!next) return std::nullopt;
        out.potionType = next;
        return out;
    }
    // fermented_spider_eye: healing -> harming, else weakness
    // (Java: it inverts beneficial base potions to their harmful twin).
    if (ingId == "minecraft:fermented_spider_eye") {
        if (type == "minecraft:healing") {
            out.potionType = "minecraft:harming";
            return out;
        }
        if (type == "minecraft:strong_healing") {
            out.potionType = "minecraft:strong_harming";
            return out;
        }
    }

    // awkward + ingredient -> base potion.
    if (type == "minecraft:awkward") {
        auto it = baseRecipes().find(ingId);
        if (it == baseRecipes().end()) return std::nullopt;
        out.potionType = it->second;
        return out;
    }
    return std::nullopt;
}

} // namespace item
