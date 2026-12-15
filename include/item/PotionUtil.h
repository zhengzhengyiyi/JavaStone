#pragma once

#include "effect/StatusEffect.h"
#include "inventory/ItemStack.h"
#include "item/Potion.h"

#include <string>
#include <vector>

namespace item {

// Java StatusEffectInstance as stored in NBT "CustomPotionEffects";
// the field type lives on ItemStack as ItemStack::CustomPotionEffect.

// ---- Potion resolution (Java PotionUtil) ----

// The Potion registry entry for a stack's "Potion" NBT tag. Returns
// Potion::empty() ("minecraft:empty") for untagged/unknown potions.
const Potion* potionForStack(const inventory::ItemStack& stack);

// Java PotionUtil.getPotionEffects(stack): registry effects followed by
// the stack's CustomPotionEffects.
std::vector<PotionEffectGrant> potionEffectsForStack(
    const inventory::ItemStack& stack);
// Same but only the custom list (Java getCustomPotionEffects).
const std::vector<inventory::ItemStack::CustomPotionEffect>& customPotionEffectsForStack(
    const inventory::ItemStack& stack);

// ---- Color (Java PotionUtil.getColor) ----

// Java ItemStack tint: CustomPotionColor NBT if present, else the
// blended potion color, else 0xF800F8 magenta for empty potions.
int potionColor(const inventory::ItemStack& stack);
int potionColor(const Potion* potion);
// Java blend: weighted by amplifier+1 over particle-showing effects,
// base 3694022 (0x3853A2) when no weighted effects.
int blendPotionColor(const std::vector<PotionEffectGrant>& effects);

// ---- Mutators ----

// Java PotionUtil.setPotion: empty potion clears the tag.
void setPotionType(inventory::ItemStack& stack,
                   const std::string& potionType);
void setCustomPotionEffects(inventory::ItemStack& stack,
    const std::vector<inventory::ItemStack::CustomPotionEffect>& effects);
void setCustomPotionColor(inventory::ItemStack& stack, int color);

// ---- Tooltip (Java PotionUtil.buildTooltip, non-attribute part) ----

// Appends potion tooltip lines: effect names ("Swiftness II (3:00)")
// colored by effect category, or "effect.none" gray when empty.
void appendPotionTooltipLines(const inventory::ItemStack& stack,
                              std::vector<std::pair<std::string, unsigned int>>& lines);

} // namespace item
