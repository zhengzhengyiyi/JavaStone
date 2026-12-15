// Java Potions class (net.minecraft.potion.Potions): every vanilla
// potion type with its exact 1.16 status effects, durations and
// amplifiers. Values verified against
// minecraftsource/net/minecraft/potion/Potions.java.

#include "item/Potion.h"

namespace item {
namespace {

using E = effect::Id;
using G = PotionEffectGrant;

constexpr int kTicksPerSecond = 20;

void registerAll() {
    // ---- Empty bases (no effects) ----
    Potion::registerPotion("minecraft:empty",   {});
    Potion::registerPotion("minecraft:water",   {});
    Potion::registerPotion("minecraft:mundane", {});
    Potion::registerPotion("minecraft:thick",   {});
    Potion::registerPotion("minecraft:awkward", {});

    // ---- Invisibility / Night Vision ----
    Potion::registerPotion("minecraft:night_vision",         {{E::NIGHT_VISION, 0, 3600}});
    Potion::registerPotion("minecraft:long_night_vision",    {{E::NIGHT_VISION, 0, 9600}},
                   "night_vision");
    Potion::registerPotion("minecraft:invisibility",         {{E::INVISIBILITY, 0, 3600}});
    Potion::registerPotion("minecraft:long_invisibility",    {{E::INVISIBILITY, 0, 9600}},
                   "invisibility");

    // ---- Leaping (Jump Boost) ----
    Potion::registerPotion("minecraft:leaping",              {{E::JUMP_BOOST, 0, 3600}});
    Potion::registerPotion("minecraft:long_leaping",         {{E::JUMP_BOOST, 0, 9600}},
                   "leaping");
    Potion::registerPotion("minecraft:strong_leaping",       {{E::JUMP_BOOST, 1, 1800}});

    // ---- Fire Resistance ----
    Potion::registerPotion("minecraft:fire_resistance",      {{E::FIRE_RESISTANCE, 0, 3600}});
    Potion::registerPotion("minecraft:long_fire_resistance", {{E::FIRE_RESISTANCE, 0, 9600}},
                   "fire_resistance");

    // ---- Swiftness (Speed) ----
    Potion::registerPotion("minecraft:swiftness",            {{E::SPEED, 0, 3600}});
    Potion::registerPotion("minecraft:long_swiftness",       {{E::SPEED, 0, 9600}},
                   "swiftness");
    Potion::registerPotion("minecraft:strong_swiftness",     {{E::SPEED, 1, 1800}});

    // ---- Slowness ----
    Potion::registerPotion("minecraft:slowness",             {{E::SLOWNESS, 0, 1800}});
    Potion::registerPotion("minecraft:long_slowness",        {{E::SLOWNESS, 0, 4800}},
                   "slowness");
    Potion::registerPotion("minecraft:strong_slowness",      {{E::SLOWNESS, 3, 400}});

    // ---- Turtle Master (Slowness IV + Resistance III) ----
    Potion::registerPotion("minecraft:turtle_master", {
        {E::SLOWNESS, 3, 400}, {E::RESISTANCE, 2, 400}});
    Potion::registerPotion("minecraft:long_turtle_master", {
        {E::SLOWNESS, 3, 800}, {E::RESISTANCE, 2, 800}},
        "turtle_master");
    Potion::registerPotion("minecraft:strong_turtle_master", {
        {E::SLOWNESS, 5, 400}, {E::RESISTANCE, 3, 400}});

    // ---- Water Breathing ----
    Potion::registerPotion("minecraft:water_breathing",      {{E::WATER_BREATHING, 0, 3600}});
    Potion::registerPotion("minecraft:long_water_breathing", {{E::WATER_BREATHING, 0, 9600}},
                   "water_breathing");

    // ---- Healing / Harming (instant) ----
    Potion::registerPotion("minecraft:healing",              {{E::INSTANT_HEALTH, 0, 1}});
    Potion::registerPotion("minecraft:strong_healing",       {{E::INSTANT_HEALTH, 1, 1}});
    Potion::registerPotion("minecraft:harming",              {{E::INSTANT_DAMAGE, 0, 1}});
    Potion::registerPotion("minecraft:strong_harming",       {{E::INSTANT_DAMAGE, 1, 1}});

    // ---- Poison ----
    Potion::registerPotion("minecraft:poison",               {{E::POISON, 0, 900}});
    Potion::registerPotion("minecraft:long_poison",          {{E::POISON, 0, 1800}},
                   "poison");
    Potion::registerPotion("minecraft:strong_poison",        {{E::POISON, 1, 432}});

    // ---- Regeneration ----
    Potion::registerPotion("minecraft:regeneration",         {{E::REGENERATION, 0, 900}});
    Potion::registerPotion("minecraft:long_regeneration",    {{E::REGENERATION, 0, 1800}},
                   "regeneration");
    Potion::registerPotion("minecraft:strong_regeneration",  {{E::REGENERATION, 1, 450}});

    // ---- Strength ----
    Potion::registerPotion("minecraft:strength",             {{E::STRENGTH, 0, 3600}});
    Potion::registerPotion("minecraft:long_strength",        {{E::STRENGTH, 0, 9600}},
                   "strength");
    Potion::registerPotion("minecraft:strong_strength",      {{E::STRENGTH, 1, 1800}});

    // ---- Weakness ----
    Potion::registerPotion("minecraft:weakness",             {{E::WEAKNESS, 0, 1800}});
    Potion::registerPotion("minecraft:long_weakness",        {{E::WEAKNESS, 0, 4800}},
                   "weakness");

    // ---- Slow Falling ----
    Potion::registerPotion("minecraft:slow_falling",         {{E::SLOW_FALLING, 0, 1800}});
    Potion::registerPotion("minecraft:long_slow_falling",    {{E::SLOW_FALLING, 0, 4800}},
                   "slow_falling");

    // ---- Luck ----
    Potion::registerPotion("minecraft:luck",                 {{E::LUCK, 0, 6000}}, "luck");
}

} // namespace

void initializePotions() { registerAll(); }

} // namespace item
