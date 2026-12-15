#pragma once

#include "effect/StatusEffect.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace item {

// Java StatusEffectInstance as stored on a Potion: effect id, amplifier
// (0-based) and duration in ticks.
struct PotionEffectGrant {
    effect::Id id;
    int amplifier;      // 0-based
    int durationTicks;  // -1 = infinite (never for potions)
};

// Java Potion (net.minecraft.potion.Potion): a registry entry holding a
// base translation name (empty = use the registry path) plus its status
// effect list. Potions are keyed by their NBT "Potion" string
// ("minecraft:swiftness").
class Potion {
public:
    Potion() = default;
    Potion(std::string name, std::string baseName,
           std::vector<PotionEffectGrant> effects)
        : name_(std::move(name)), baseName_(std::move(baseName)),
          effects_(std::move(effects)) {}
    // Java Potion(StatusEffectInstance...) — no base name.
    Potion(std::string name, std::vector<PotionEffectGrant> effects)
        : name_(std::move(name)), effects_(std::move(effects)) {}

    const std::string& name() const { return name_; }
    // Java baseName: variants like "long_swiftness" translate as
    // "swiftness"; empty means the registry path is used.
    const std::string& baseName() const { return baseName_; }
    const std::vector<PotionEffectGrant>& effects() const { return effects_; }
    bool hasInstantEffect() const;

    // Java Potion.byId / Registry.POTION lookup by NBT "Potion" value.
    static const Potion* byName(const std::string& id);
    // Java Potions.EMPTY — the fallback for missing/unknown types.
    static const Potion* empty();
    // Registry insert used by initializePotions (Java Registry.register).
    // baseName empty = use the registry path for translation.
    static void registerPotion(const std::string& name,
                               std::vector<PotionEffectGrant> effects,
                               const std::string& baseName = "");

private:
    std::string name_;
    std::string baseName_;
    std::vector<PotionEffectGrant> effects_;
};

// Java Potions class: registers every vanilla potion type. Called once
// during item bootstrap (item::initialize).
void initializePotions();

} // namespace item
