#include "item/PotionUtil.h"

#include "effect/StatusEffect.h"
#include "util/text/TranslationStorage.h"

namespace item {
namespace {

constexpr int kEmptyPotionColor = 0xF800F8;
constexpr int kBaseBlendColor = 3694022; // 0x3853A2

// Java StatusEffectInstance.getTranslationKey: "effect.<namespace>.<id>".
std::string effectDisplayName(effect::Id id, int amplifier) {
    const std::string key =
        "effect.minecraft." + std::string(effect::name(id));
    std::string name = Texts::I18n::hasTranslation(key)
        ? Texts::I18n::translate(key)
        : std::string(effect::name(id));
    if (amplifier > 0) {
        // Java "potion.potency.<amplifier>" ("II", "III", ...).
        const std::string key = "potion.potency." + std::to_string(amplifier);
        name += " " + (Texts::I18n::hasTranslation(key)
                           ? Texts::I18n::translate(key)
                           : std::to_string(amplifier + 1));
    }
    return name;
}

// Java StatusEffect attribute modifier table: effect id -> {attribute
// lang key, operation id (0 add, 1 mul-base, 2 mul-total), base value,
// damageScaled (DamageModifierStatusEffect: amount = value*(amp+1)
// ignoring the modifier's own value — same formula here)}.
struct AttrMod {
    const char* attrKey;
    int op;
    double value;
};
bool attrModFor(effect::Id id, AttrMod& out) {
    switch (id) {
        case effect::Id::SPEED:            out = {"attribute.name.generic.movement_speed", 2, 0.2}; break;
        case effect::Id::SLOWNESS:         out = {"attribute.name.generic.movement_speed", 2, -0.15}; break;
        case effect::Id::HASTE:            out = {"attribute.name.generic.attack_speed", 2, 0.1}; break;
        case effect::Id::MINING_FATIGUE:   out = {"attribute.name.generic.attack_speed", 2, -0.1}; break;
        case effect::Id::STRENGTH:         out = {"attribute.name.generic.attack_damage", 0, 3.0}; break;
        case effect::Id::WEAKNESS:         out = {"attribute.name.generic.attack_damage", 0, -4.0}; break;
        case effect::Id::HEALTH_BOOST:     out = {"attribute.name.generic.max_health", 0, 4.0}; break;
        case effect::Id::LUCK:             out = {"attribute.name.generic.luck", 0, 1.0}; break;
        case effect::Id::UNLUCK:           out = {"attribute.name.generic.luck", 0, -1.0}; break;
        default: return false;
    }
    return true;
}

std::string formatModifierAmount(double v) {
    // Java ItemStack.MODIFIER_FORMAT = DecimalFormat("0.##").
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

unsigned int tooltipColor(effect::Id id) {
    switch (effect::kind(id)) {
        case effect::Kind::BENEFICIAL: return 0xFF55FFFFu; // AQUA
        case effect::Kind::HARMFUL:    return 0xFFFF5555u; // RED
        case effect::Kind::NEUTRAL:    return 0xFFAAAAAAu; // GRAY
    }
    return 0xFFAAAAAAu;
}

} // namespace

const Potion* potionForStack(const inventory::ItemStack& stack) {
    if (stack.potionType.empty()) return Potion::empty();
    if (const Potion* p = Potion::byName(stack.potionType)) return p;
    return Potion::empty();
}

std::vector<PotionEffectGrant> potionEffectsForStack(
    const inventory::ItemStack& stack) {
    std::vector<PotionEffectGrant> out;
    if (const Potion* p = potionForStack(stack)) {
        out.insert(out.end(), p->effects().begin(), p->effects().end());
    }
    for (const auto& c : stack.customPotionEffects) {
        out.push_back({c.id, c.amplifier, c.durationTicks});
    }
    return out;
}

const std::vector<inventory::ItemStack::CustomPotionEffect>& customPotionEffectsForStack(
    const inventory::ItemStack& stack) {
    return stack.customPotionEffects;
}

int blendPotionColor(const std::vector<PotionEffectGrant>& effects) {
    // Java PotionUtil.getColor(Collection): weighted by amplifier+1,
    // only particle-showing effects count. PotionEffectGrant has no
    // particle flag (registry potions always show) — custom effects are
    // checked separately below via potionColor(stack).
    float r = 0.f, g = 0.f, b = 0.f;
    int weight = 0;
    for (const auto& e : effects) {
        const int c = effect::color(e.id);
        const int w = e.amplifier + 1;
        r += (float)(w * ((c >> 16) & 0xFF)) / 255.0f;
        g += (float)(w * ((c >> 8) & 0xFF)) / 255.0f;
        b += (float)(w * (c & 0xFF)) / 255.0f;
        weight += w;
    }
    if (weight == 0) return kBaseBlendColor;
    r = r / weight * 255.0f;
    g = g / weight * 255.0f;
    b = b / weight * 255.0f;
    auto clamp255 = [](float v) {
        return static_cast<int>(v < 0.f ? 0.f : v > 255.f ? 255.f : v);
    };
    return (clamp255(r) << 16) | (clamp255(g) << 8) | clamp255(b);
}

int potionColor(const Potion* potion) {
    if (!potion || potion == Potion::empty()) return kEmptyPotionColor;
    return blendPotionColor(potion->effects());
}

int potionColor(const inventory::ItemStack& stack) {
    if (stack.customPotionColor >= 0) return stack.customPotionColor;
    const Potion* p = potionForStack(stack);
    if (p == Potion::empty()) return kEmptyPotionColor;
    // Custom effects participate in the blend (they all show particles
    // unless flagged otherwise — treat grants as visible here).
    std::vector<PotionEffectGrant> effects = p->effects();
    for (const auto& c : stack.customPotionEffects) {
        if (c.showParticles)
            effects.push_back({c.id, c.amplifier, c.durationTicks});
    }
    return blendPotionColor(effects);
}

void setPotionType(inventory::ItemStack& stack,
                   const std::string& potionType) {
    stack.potionType = potionType == "minecraft:empty" ? "" : potionType;
}

void setCustomPotionEffects(inventory::ItemStack& stack,
                            const std::vector<inventory::ItemStack::CustomPotionEffect>& effects) {
    stack.customPotionEffects = effects;
}

void setCustomPotionColor(inventory::ItemStack& stack, int color) {
    stack.customPotionColor = color;
}

void appendPotionTooltipLines(
    const inventory::ItemStack& stack,
    std::vector<std::pair<std::string, unsigned int>>& lines) {
    const auto grants = potionEffectsForStack(stack);
    if (grants.empty()) {
        lines.emplace_back(
            Texts::I18n::hasTranslation("effect.none")
                ? Texts::I18n::translate("effect.none") : "No effect",
            0xFFAAAAAAu);
        return;
    }
    std::vector<std::pair<std::string, unsigned int>> attrLines;
    for (const auto& e : grants) {
        AttrMod mod{};
        if (!attrModFor(e.id, mod)) continue;
        // Java: amount = adjustModifierAmount(amplifier, modifier);
        // MULTIPLY ops display value*100 as a percent.
        double amount = mod.value * (e.amplifier + 1);
        double display = (mod.op == 1 || mod.op == 2) ? amount * 100.0
                                                    : amount;
        const std::string attrName =
            Texts::I18n::hasTranslation(mod.attrKey)
                ? Texts::I18n::translate(mod.attrKey) : mod.attrKey;
        if (display > 0.0) {
            attrLines.emplace_back(
                Texts::I18n::translate("attribute.modifier.plus." +
                                       std::to_string(mod.op),
                                       {formatModifierAmount(display), attrName}),
                0xFF5555FFFFu); // BLUE
        } else if (display < 0.0) {
            attrLines.emplace_back(
                Texts::I18n::translate("attribute.modifier.take." +
                                       std::to_string(mod.op),
                                       {formatModifierAmount(-display), attrName}),
                0xFFFF5555u); // RED
        }
    }
    for (const auto& e : grants) {
        std::string name = effectDisplayName(e.id, e.amplifier);
        if (e.durationTicks > 20) {
            // Java ChatUtil.ticksToString: total seconds -> "M:SS"
            // (minutes may exceed 59; seconds zero-padded).
            const int totalSeconds = e.durationTicks / 20;
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%d:%02d",
                          totalSeconds / 60, totalSeconds % 60);
            name += " (" + std::string(buf) + ")";
        }
        lines.emplace_back(name, tooltipColor(e.id));
    }
    if (!attrLines.empty()) {
        lines.emplace_back("", 0xFFFFFFFFu);
        lines.emplace_back(
            Texts::I18n::hasTranslation("potion.whenDrank")
                ? Texts::I18n::translate("potion.whenDrank")
                : "When Applied:",
            0xFFAA00AAu); // DARK_PURPLE
        for (const auto& l : attrLines) lines.push_back(l);
    }
}

} // namespace item
