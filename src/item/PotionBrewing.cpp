// Potion registry + PotionBrewing recipes for JavaStone.
//
// potionType strings mirror Java's Potion registry names
// ("minecraft:swiftness", "minecraft:strong_healing", ...). Durations and
// amplifiers follow Java 1.14.4 PotionBrewing/Potion values; instant
// potions (healing/harming) carry INSTANT_* effects.

#include "item/PotionBrewing.h"
#include "util/text/TranslationStorage.h"
#include "inventory/ItemRegistry.h"

#include <unordered_map>

namespace item {
namespace {

using G = PotionEffectGrant;
using Id = effect::Id;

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
    // Java PotionUtil.getPotion(tag).getEffects(): the Potion registry
    // (src/item/Potions.cpp) carries the canonical 1.16 values.
    if (const Potion* p = Potion::byName(potionType)) return p->effects();
    return empty;
}

std::string potionTypeDisplayName(const std::string& potionType) {
    // Java Potion.finishTranslationKey("potion.effect."): base potions
    // use their registry path, variants reuse baseName.
    if (const Potion* p = Potion::byName(potionType)) {
        const std::string& base =
            p->baseName().empty() ? p->name().substr(10) : p->baseName();
        // Java Potion.finishTranslationKey("item.minecraft.potion.effect.")
        // — splash/lingering use their own prefixes; callers pick.
        const std::string key = "item.minecraft.potion.effect." + base;
        if (Texts::I18n::hasTranslation(key))
            return Texts::I18n::translate(key);
    }
    return std::string();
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
