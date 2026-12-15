#pragma once

#include "effect/StatusEffect.h"
#include "inventory/ItemStack.h"
#include "item/Potion.h"

#include <optional>
#include <string>
#include <vector>

namespace item {

// PotionEffectGrant is defined in item/Potion.h (shared with the
// Potion registry).

// Java Potion registry -> status effects. `potionType` is the NBT
// "Potion" string (e.g. "minecraft:swiftness", "minecraft:strong_healing").
// Returns the effect list for drinkable potions; instant effects
// (healing/harming) are included — the caller applies them once.
// Empty/unknown types (water, mundane, thick, awkward) grant nothing.
const std::vector<PotionEffectGrant>& potionEffectsFor(
    const std::string& potionType);

// Short display suffix for item names/tooltips ("Potion of Swiftness").
// Returns "" for untyped potion items.
std::string potionTypeDisplayName(const std::string& potionType);

// ---- Brewing recipes ----------------------------------------------------

// Java PotionBrewing: given the potion stack in a brewing slot and the
// ingredient stack in the ingredient slot, returns the resulting stack
// (potionType and/or item id changed) or nullopt when no recipe matches.
// Handles: water_bottle+nether_wart->awkward, awkward+ingredient->base
// potion, redstone->long variant, glowstone->strong variant,
// gunpowder->splash_potion, dragon_breath->lingering_potion,
// fermented_spider_eye->weakness (or harming on healing).
std::optional<inventory::ItemStack> brewResult(
    const inventory::ItemStack& potion, const inventory::ItemStack& ingredient);

} // namespace item
