#pragma once

#include "block/Blocks.h"
#include "effect/StatusEffect.h"
#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace inventory {

// Java FireworkExplosion NBT: one burst of a firework rocket/star.
// type: 0 small ball, 1 large ball, 2 star, 3 creeper, 4 burst (broken).
// colors/fadeColors are packed 0xRRGGBB ints (dye -> RGB at craft time).
struct FireworkExplosion {
    int type = 0;
    std::vector<int> colors;
    std::vector<int> fadeColors;
    bool fade = false;
    bool trail = false;
    // Java FireworkExplosion "Flicker" (twinkle) — glowstone_dust modifier.
    bool flicker = false;

    bool operator==(const FireworkExplosion& other) const {
        return type == other.type && colors == other.colors &&
            fadeColors == other.fadeColors && fade == other.fade &&
            trail == other.trail && flicker == other.flicker;
    }
    bool operator!=(const FireworkExplosion& other) const {
        return !(*this == other);
    }
};

/**
 * ItemStack following Java's ItemStack
 * Represents a stack of items in an inventory slot
 */
class ItemStack {
public:
    int item = 0; // Item ID
    int count = 0; // Stack size
    int damage = 0; // Item damage
    // Custom display name decoded from the stack's NBT display.Name tag,
    // already rendered to §-format text (empty = use the registry name).
    std::string customName;
    // Raw display.Name payload exactly as it appeared in the NBT tag
    // (JSON text component or plain string). Kept so remote-Java clients
    // can echo the tag back byte-identically inside ClickWindow/creative
    // ItemStacks; empty means "synthesize {"text":...} from customName".
    std::string displayNameJson;
    // filled_map's map id from the root "map" int NBT tag (-1 = none/other).
    int mapId = -1;
    // Java "Enchantments" NBT list — regular gear enchants.
    std::vector<enchantment::Slot> enchantments;
    // Java "StoredEnchantments" NBT list — only enchanted_book uses this;
    // the anvil moves them onto the target item.
    std::vector<enchantment::Slot> storedEnchantments;
    // Writable/written book NBT: "pages" string list, "title", "author".
    // writable_book pages are plain text; written_book pages are JSON
    // text-component strings (Java Text.Serializer format).
    std::vector<std::string> bookPages;
    std::string bookTitle;
    std::string bookAuthor;
    // Written book "generation" NBT int (book.generation.0..3 display).
    int bookGeneration = 0;
    // Java Potion NBT "Potion" string on potion/splash_potion/
    // lingering_potion (e.g. "minecraft:swiftness", "minecraft:strong_healing").
    // Empty for every other item.
    std::string potionType;
    // Java PotionUtil NBT: "CustomPotionColor" int (item tint override)
    // and "CustomPotionEffects" list (extra StatusEffectInstances
    // appended to the base potion's effects).
    int customPotionColor = -1;
    struct CustomPotionEffect {
        effect::Id id = effect::Id::SPEED;
        int amplifier = 0;
        int durationTicks = 0;
        bool showParticles = true;
    };
    std::vector<CustomPotionEffect> customPotionEffects;
    // FireworkRocket NBT "Fireworks" compound: "Flight" byte (rocket boost
    // length) plus the "Explosions" list (one entry per firework_star
    // crafted into the rocket). firework_star stacks carry exactly one
    // explosion in fireworkExplosions.
    int fireworkFlight = 0;
    std::vector<FireworkExplosion> fireworkExplosions;

    ItemStack() = default;
    ItemStack(int item, int count, int damage = 0)
        : item(item), count(count), damage(damage) {}

    bool isEmpty() const { return count <= 0; }
    int getMaxCount() const { return itemMaxStackCount(item); }
};

// ItemStack.areItemsEqual + NBT equality: two stacks "match" for merge/
// pickup purposes only when id, damage and all stack extras agree —
// two enchanted books with different StoredEnchantments must not merge.
inline bool itemStackDataEqual(const ItemStack& a, const ItemStack& b) {
    return a.item == b.item && a.damage == b.damage &&
        a.customName == b.customName && a.displayNameJson == b.displayNameJson &&
        a.mapId == b.mapId &&
        a.enchantments == b.enchantments &&
        a.storedEnchantments == b.storedEnchantments &&
        a.bookPages == b.bookPages && a.bookTitle == b.bookTitle &&
        a.bookAuthor == b.bookAuthor && a.bookGeneration == b.bookGeneration &&
        a.potionType == b.potionType &&
        a.customPotionColor == b.customPotionColor &&
        a.customPotionEffects.size() == b.customPotionEffects.size() &&
        std::equal(a.customPotionEffects.begin(), a.customPotionEffects.end(),
                   b.customPotionEffects.begin(),
                   [](const ItemStack::CustomPotionEffect& x,
                      const ItemStack::CustomPotionEffect& y) {
                       return x.id == y.id && x.amplifier == y.amplifier &&
                              x.durationTicks == y.durationTicks &&
                              x.showParticles == y.showParticles;
                   }) &&
        a.fireworkFlight == b.fireworkFlight &&
        a.fireworkExplosions == b.fireworkExplosions;
}

// FireworkExplosion list <-> single string for compact save/packet fields:
// explosions joined by ';', fields by '|': type|fade|trail|flicker|colors|
// fadeColors, colour lists comma-separated ints ('-' when empty).
inline std::string encodeFireworkExplosions(
    const std::vector<FireworkExplosion>& explosions) {
    std::string out;
    auto joinInts = [](const std::vector<int>& v) {
        std::string s;
        for (std::size_t i = 0; i < v.size(); ++i) {
            if (i) s += ',';
            s += std::to_string(v[i]);
        }
        return s.empty() ? std::string("-") : s;
    };
    for (std::size_t i = 0; i < explosions.size(); ++i) {
        if (i) out += ';';
        const auto& e = explosions[i];
        out += std::to_string(e.type);
        out += '|';
        out += e.fade ? '1' : '0';
        out += '|';
        out += e.trail ? '1' : '0';
        out += '|';
        out += e.flicker ? '1' : '0';
        out += '|';
        out += joinInts(e.colors);
        out += '|';
        out += joinInts(e.fadeColors);
    }
    return out;
}
inline std::vector<FireworkExplosion> decodeFireworkExplosions(
    const std::string& encoded) {
    std::vector<FireworkExplosion> out;
    if (encoded.empty()) return out;
    auto split = [](const std::string& s, char sep) {
        std::vector<std::string> parts;
        std::size_t pos = 0;
        while (pos <= s.size()) {
            const std::size_t next = s.find(sep, pos);
            if (next == std::string::npos) {
                parts.push_back(s.substr(pos));
                break;
            }
            parts.push_back(s.substr(pos, next - pos));
            pos = next + 1;
        }
        return parts;
    };
    auto parseInts = [&](const std::string& s) {
        std::vector<int> v;
        if (s == "-") return v;
        for (const auto& part : split(s, ',')) {
            try { v.push_back(std::stoi(part)); }
            catch (...) {}
        }
        return v;
    };
    for (const auto& part : split(encoded, ';')) {
        const auto fields = split(part, '|');
        if (fields.size() < 6) continue;
        FireworkExplosion e;
        try { e.type = std::stoi(fields[0]); }
        catch (...) { e.type = 0; }
        e.fade = fields[1] == "1";
        e.trail = fields[2] == "1";
        e.flicker = fields[3] == "1";
        e.colors = parseInts(fields[4]);
        e.fadeColors = parseInts(fields[5]);
        out.push_back(std::move(e));
    }
    return out;
}

// CustomPotionEffects list <-> single string for compact save fields:
// entries joined by ';', fields by '|': id|amplifier|durationTicks|
// showParticles.
inline std::string encodeCustomPotionEffects(
    const std::vector<ItemStack::CustomPotionEffect>& effects) {
    std::string out;
    for (std::size_t i = 0; i < effects.size(); ++i) {
        if (i) out += ';';
        const auto& e = effects[i];
        out += std::to_string(static_cast<int>(e.id));
        out += '|';
        out += std::to_string(e.amplifier);
        out += '|';
        out += std::to_string(e.durationTicks);
        out += '|';
        out += e.showParticles ? '1' : '0';
    }
    return out;
}
inline std::vector<ItemStack::CustomPotionEffect> decodeCustomPotionEffects(
    const std::string& encoded) {
    std::vector<ItemStack::CustomPotionEffect> out;
    if (encoded.empty()) return out;
    std::size_t pos = 0;
    while (pos <= encoded.size()) {
        const std::size_t next = encoded.find(';', pos);
        const std::string part = encoded.substr(
            pos, next == std::string::npos ? std::string::npos : next - pos);
        std::size_t fpos = 0;
        std::string fields[4];
        int fi = 0;
        while (fi < 4 && fpos <= part.size()) {
            const std::size_t fnext = part.find('|', fpos);
            fields[fi++] = part.substr(
                fpos, fnext == std::string::npos
                           ? std::string::npos : fnext - fpos);
            if (fnext == std::string::npos) break;
            fpos = fnext + 1;
        }
        if (fi == 4) {
            ItemStack::CustomPotionEffect e;
            try {
                const int id = std::stoi(fields[0]);
                if (id >= 1 && id <= 32)
                    e.id = static_cast<effect::Id>(id);
                e.amplifier = std::stoi(fields[1]);
                e.durationTicks = std::stoi(fields[2]);
                e.showParticles = fields[3] == "1";
                out.push_back(e);
            } catch (...) {}
        }
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    return out;
}

// Copy a stack keeping every NBT-ish field, changing only the count —
// the safe way to split/merge stacks without dropping enchantments,
// book pages, custom names or map ids.
inline ItemStack itemStackWithCount(const ItemStack& stack, int newCount) {
    ItemStack out = stack;
    out.count = newCount;
    return out;
}

// Book page list <-> single string for compact save fields: pages are
// joined with US (0x1f), a control char that typed book text can never
// contain (Java's own pages tag can't produce it through the editor).
inline std::string encodeBookPages(const std::vector<std::string>& pages) {
    std::string out;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        if (i) out += '\x1f';
        out += pages[i];
    }
    return out;
}
inline std::vector<std::string> decodeBookPages(const std::string& encoded) {
    std::vector<std::string> pages;
    std::size_t pos = 0;
    while (pos <= encoded.size()) {
        const std::size_t sep = encoded.find('\x1f', pos);
        if (sep == std::string::npos) {
            pages.push_back(encoded.substr(pos));
            break;
        }
        pages.push_back(encoded.substr(pos, sep - pos));
        pos = sep + 1;
    }
    if (pages.size() == 1 && pages[0].empty()) pages.clear();
    return pages;
}

// Defined in ItemRegistry.cpp; resolves through the item registry table.
std::optional<std::uint16_t> blockIdForItem(int itemId);

} // namespace inventory
