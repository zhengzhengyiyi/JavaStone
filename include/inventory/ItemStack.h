#pragma once

#include "block/Blocks.h"

#include <cstdint>
#include <optional>
#include <string>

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

    ItemStack() = default;
    ItemStack(int item, int count, int damage = 0)
        : item(item), count(count), damage(damage) {}

    bool isEmpty() const { return count <= 0; }
    int getMaxCount() const { return 64; } // Default max stack size
};

inline std::optional<std::uint16_t> blockIdForItem(int itemId) {
    switch (itemId) {
    case 1: return static_cast<std::uint16_t>(block::BlockId::DIRT);
    case 2: return static_cast<std::uint16_t>(block::BlockId::STONE);
    case 3: return static_cast<std::uint16_t>(block::Blocks::getId("minecraft:oak_log"));
    default: return std::nullopt;
    }
}

} // namespace inventory
