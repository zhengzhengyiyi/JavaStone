#pragma once

#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"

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
    // Custom display name decoded from the stack's NBT display.Name tag,
    // already rendered to §-format text (empty = use the registry name).
    std::string customName;
    // filled_map's map id from the root "map" int NBT tag (-1 = none/other).
    int mapId = -1;

    ItemStack() = default;
    ItemStack(int item, int count, int damage = 0)
        : item(item), count(count), damage(damage) {}

    bool isEmpty() const { return count <= 0; }
    int getMaxCount() const {
        if (const ItemDefinition* def = ItemRegistry::byId(item))
            return def->maxCount;
        return 64;
    }
};

// Defined in ItemRegistry.cpp; resolves through the item registry table.
std::optional<std::uint16_t> blockIdForItem(int itemId);

} // namespace inventory
