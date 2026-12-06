#include "effect/StatusEffect.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace effect {
namespace {

struct Def {
    Id id;
    const char* name;
    const char* translationKey;
    Kind kind;
    int color;
    bool instant;
};

// Java StatusEffects registry: raw ids, snake_case names, type colours.
const Def kDefs[] = {
    {Id::SPEED,                "speed",                "effect.speed",                Kind::BENEFICIAL, 8171462,  false},
    {Id::SLOWNESS,             "slowness",             "effect.slowness",             Kind::HARMFUL,    5926017,  false},
    {Id::HASTE,                "haste",                "effect.haste",                Kind::BENEFICIAL, 14270531, false},
    {Id::MINING_FATIGUE,       "mining_fatigue",       "effect.mining_fatigue",       Kind::HARMFUL,    4866583,  false},
    {Id::STRENGTH,             "strength",             "effect.strength",             Kind::BENEFICIAL, 9643043,  false},
    {Id::INSTANT_HEALTH,       "instant_health",       "effect.instant_health",       Kind::BENEFICIAL, 16262179, true},
    {Id::INSTANT_DAMAGE,       "instant_damage",       "effect.instant_damage",       Kind::HARMFUL,    4393481,  true},
    {Id::JUMP_BOOST,           "jump_boost",           "effect.jump_boost",           Kind::BENEFICIAL, 2293580,  false},
    {Id::NAUSEA,               "nausea",               "effect.nausea",               Kind::HARMFUL,    5578058,  false},
    {Id::REGENERATION,         "regeneration",         "effect.regeneration",         Kind::BENEFICIAL, 13458603, false},
    {Id::RESISTANCE,           "resistance",           "effect.resistance",           Kind::BENEFICIAL, 10044730, false},
    {Id::FIRE_RESISTANCE,      "fire_resistance",      "effect.fire_resistance",      Kind::BENEFICIAL, 14981690, false},
    {Id::WATER_BREATHING,      "water_breathing",      "effect.water_breathing",      Kind::BENEFICIAL, 3035801,  false},
    {Id::INVISIBILITY,         "invisibility",         "effect.invisibility",         Kind::BENEFICIAL, 8356754,  false},
    {Id::BLINDNESS,            "blindness",            "effect.blindness",            Kind::HARMFUL,    2039587,  false},
    {Id::NIGHT_VISION,         "night_vision",         "effect.night_vision",         Kind::BENEFICIAL, 0x1F1FA1,  false},
    {Id::HUNGER,               "hunger",               "effect.hunger",               Kind::HARMFUL,    5797459,  false},
    {Id::WEAKNESS,             "weakness",             "effect.weakness",             Kind::HARMFUL,    0x484D48,  false},
    {Id::POISON,               "poison",               "effect.poison",               Kind::HARMFUL,    5149489,  false},
    {Id::WITHER,               "wither",               "effect.wither",               Kind::HARMFUL,    3484199,  false},
    {Id::HEALTH_BOOST,         "health_boost",         "effect.health_boost",         Kind::BENEFICIAL, 16284963, false},
    {Id::ABSORPTION,           "absorption",           "effect.absorption",           Kind::BENEFICIAL, 0x2552A5,  false},
    {Id::SATURATION,           "saturation",           "effect.saturation",           Kind::BENEFICIAL, 16262179, true},
    {Id::GLOWING,              "glowing",              "effect.glowing",              Kind::NEUTRAL,    9740385,  false},
    {Id::LEVITATION,           "levitation",           "effect.levitation",           Kind::HARMFUL,    0xCEFFFF,  false},
    {Id::LUCK,                 "luck",                 "effect.luck",                 Kind::BENEFICIAL, 0x339900,  false},
    {Id::UNLUCK,               "unluck",               "effect.unluck",               Kind::HARMFUL,    12624973, false},
    {Id::SLOW_FALLING,         "slow_falling",         "effect.slow_falling",         Kind::BENEFICIAL, 16773073, false},
    {Id::CONDUIT_POWER,        "conduit_power",        "effect.conduit_power",        Kind::BENEFICIAL, 1950417,  false},
    {Id::DOLPHINS_GRACE,       "dolphins_grace",       "effect.dolphins_grace",       Kind::BENEFICIAL, 8954814,  false},
    {Id::BAD_OMEN,             "bad_omen",             "effect.bad_omen",             Kind::NEUTRAL,    745784,   false},
    {Id::HERO_OF_THE_VILLAGE,  "hero_of_the_village",  "effect.hero_of_the_village",  Kind::BENEFICIAL, 0x44FF44,  false},
};

const Def* defOf(Id id) {
    for (const Def& d : kDefs)
        if (d.id == id) return &d;
    return nullptr;
}

// Java LivingEntity.addStatusEffect -> StatusEffectInstance.isDurationBelow:
// a new instance replaces the old only with a higher amplifier, or the
// same amplifier and a longer remaining duration (infinite always wins).
bool isDurationBelow(const ActiveEffect& old, const ActiveEffect& next) {
    if (old.amplifier != next.amplifier)
        return old.amplifier < next.amplifier;
    const bool oldInf = old.durationTicks < 0;
    const bool nextInf = next.durationTicks < 0;
    if (oldInf != nextInf) return !oldInf;   // infinite is never "below"
    if (oldInf) return false;
    return old.durationTicks < next.durationTicks;
}

} // namespace

std::optional<Id> byName(std::string_view name) {
    std::string lower;
    lower.reserve(name.size());
    for (char c : name)
        lower.push_back(static_cast<char>(std::tolower(
            static_cast<unsigned char>(c))));
    // Accept "minecraft:speed" as well as "speed".
    if (lower.rfind("minecraft:", 0) == 0) lower.erase(0, 10);
    for (const Def& d : kDefs)
        if (lower == d.name) return d.id;
    return std::nullopt;
}

std::string_view name(Id id) {
    const Def* d = defOf(id);
    return d ? std::string_view(d->name) : std::string_view("unknown");
}

std::string_view translationKey(Id id) {
    const Def* d = defOf(id);
    return d ? std::string_view(d->translationKey) : std::string_view("");
}

Kind kind(Id id) {
    const Def* d = defOf(id);
    return d ? d->kind : Kind::NEUTRAL;
}

bool isInstant(Id id) {
    const Def* d = defOf(id);
    return d && d->instant;
}

bool showsIcon(Id id) {
    const Def* d = defOf(id);
    return d && !d->instant;
}

const ActiveEffect* find(const EffectList& effects, Id id) {
    for (const auto& e : effects)
        if (e.id == id) return &e;
    return nullptr;
}

int amplifier(const EffectList& effects, Id id) {
    const ActiveEffect* e = find(effects, id);
    return e ? e->amplifier : -1;
}

bool has(const EffectList& effects, Id id) {
    return find(effects, id) != nullptr;
}

bool apply(EffectList& effects, Id id, int amplifier_, int durationTicks) {
    if (const Def* d = defOf(id); !d || d->instant) {
        // Instant effects are handled by the caller; they never persist.
        return false;
    }
    ActiveEffect next{id, amplifier_, durationTicks, durationTicks};
    auto it = std::find_if(effects.begin(), effects.end(),
                           [&](const ActiveEffect& e) { return e.id == id; });
    if (it == effects.end()) {
        effects.push_back(next);
        return true;
    }
    if (!isDurationBelow(*it, next)) return false;
    const int oldDuration = it->durationTicks;
    const int oldMax = it->maxDurationTicks;
    *it = next;
    // Keep the larger maxDuration for icon fade purposes.
    it->maxDurationTicks = std::max(oldMax, durationTicks);
    (void)oldDuration;
    return true;
}

bool tick(EffectList& effects) {
    bool changed = false;
    for (auto it = effects.begin(); it != effects.end();) {
        if (it->durationTicks >= 0 && --it->durationTicks <= 0) {
            it = effects.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    return changed;
}

void clear(EffectList& effects) { effects.clear(); }

bool clear(EffectList& effects, Id id) {
    const auto size = effects.size();
    effects.erase(std::remove_if(effects.begin(), effects.end(),
                                 [&](const ActiveEffect& e) { return e.id == id; }),
                  effects.end());
    return effects.size() != size;
}

void prune(EffectList& effects) {
    effects.erase(std::remove_if(effects.begin(), effects.end(),
                                 [](const ActiveEffect& e) {
                                     return e.durationTicks == 0;
                                 }),
                  effects.end());
}

int color(Id id) {
    const Def* d = defOf(id);
    return d ? d->color : 0xFFFFFF;
}

} // namespace effect
