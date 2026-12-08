#pragma once

#include "block/Blocks.h"
#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace inventory {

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
        a.customName == b.customName && a.mapId == b.mapId &&
        a.enchantments == b.enchantments &&
        a.storedEnchantments == b.storedEnchantments &&
        a.bookPages == b.bookPages && a.bookTitle == b.bookTitle &&
        a.bookAuthor == b.bookAuthor && a.bookGeneration == b.bookGeneration &&
        a.potionType == b.potionType;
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
