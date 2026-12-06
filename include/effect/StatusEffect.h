#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace effect {

// Java StatusEffects registry (net.minecraft.entity.effect.StatusEffects).
// The uint8_t value mirrors Java's raw effect id so save/sync formats stay
// familiar; names use Java's snake_case identifiers.
enum class Id : std::uint8_t {
    SPEED = 1,
    SLOWNESS = 2,
    HASTE = 3,
    MINING_FATIGUE = 4,
    STRENGTH = 5,
    INSTANT_HEALTH = 6,
    INSTANT_DAMAGE = 7,
    JUMP_BOOST = 8,
    NAUSEA = 9,
    REGENERATION = 10,
    RESISTANCE = 11,
    FIRE_RESISTANCE = 12,
    WATER_BREATHING = 13,
    INVISIBILITY = 14,
    BLINDNESS = 15,
    NIGHT_VISION = 16,
    HUNGER = 17,
    WEAKNESS = 18,
    POISON = 19,
    WITHER = 20,
    HEALTH_BOOST = 21,
    ABSORPTION = 22,
    SATURATION = 23,
    GLOWING = 24,
    LEVITATION = 25,
    LUCK = 26,
    UNLUCK = 27,
    SLOW_FALLING = 28,
    CONDUIT_POWER = 29,
    DOLPHINS_GRACE = 30,
    BAD_OMEN = 31,
    HERO_OF_THE_VILLAGE = 32,
};

// Java StatusEffectInstance: one active effect on a living entity.
// durationTicks < 0 means infinite (Java duration -1).
struct ActiveEffect {
    Id id = Id::SPEED;
    int amplifier = 0;          // 0-based; amplifier+1 = effect level
    int durationTicks = 0;
    int maxDurationTicks = 0;   // for HUD fade/icon rendering
};

using EffectList = std::vector<ActiveEffect>;

// Registry lookups.
std::optional<Id> byName(std::string_view name);
std::string_view name(Id id);
std::string_view translationKey(Id id);
// Java StatusEffectType: beneficial/harmful/neutral — used for HUD tinting.
enum class Kind { BENEFICIAL, HARMFUL, NEUTRAL };
Kind kind(Id id);
// True for Java InstantStatusEffect entries (instant_health,
// instant_damage, saturation) — they apply once and never persist.
bool isInstant(Id id);
// True when the effect should show in the HUD icon row (Java
// shouldShowIcon; ambient/hidden variants are not modelled).
bool showsIcon(Id id);

// Effect-list helpers (Java LivingEntity.getStatusEffect / hasStatusEffect).
const ActiveEffect* find(const EffectList& effects, Id id);
int amplifier(const EffectList& effects, Id id); // -1 when absent
bool has(const EffectList& effects, Id id);

// Java LivingEntity.addStatusEffect: replaces an existing entry of the
// same type; higher amplifier wins, then longer remaining duration.
// Returns true when the list changed.
bool apply(EffectList& effects, Id id, int amplifier, int durationTicks);
// Java StatusEffectInstance.update: ticks every active effect down and
// drops expired entries. Instant effects are never stored. Returns true
// when the list changed.
bool tick(EffectList& effects);
void clear(EffectList& effects);
bool clear(EffectList& effects, Id id);
// Drops expired entries without decrementing (used when syncing).
void prune(EffectList& effects);

// Numeric effect colours from Java StatusEffects (for HUD icons).
int color(Id id);

} // namespace effect
