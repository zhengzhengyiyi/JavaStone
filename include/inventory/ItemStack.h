#pragma once

#include <cstdint>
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

} // namespace inventory
