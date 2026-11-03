#pragma once

#include "inventory/ItemStack.h"

#include <array>
#include <cstdint>

namespace inventory {

/**
 * PlayerInventory following Java's PlayerInventory
 * Contains main inventory, armor, and off-hand slots
 */
class PlayerInventory {
public:
    static constexpr int MAIN_SIZE = 36;
    static constexpr int ARMOR_SIZE = 4;
    static constexpr int OFFHAND_SIZE = 1;
    static constexpr int HOTBAR_SIZE = 9;

    PlayerInventory();

    ItemStack getMainHandStack() const;
    ItemStack getStack(int slot) const;
    void setStack(int slot, const ItemStack& stack);
    int getSelectedSlot() const { return selectedSlot_; }
    void setSelectedSlot(int slot) { selectedSlot_ = slot; }

    // Main inventory (36 slots: 9 hotbar + 27 main)
    std::array<ItemStack, MAIN_SIZE> main;
    // Armor inventory (4 slots: head, chest, legs, feet)
    std::array<ItemStack, ARMOR_SIZE> armor;
    // Off-hand (1 slot)
    std::array<ItemStack, OFFHAND_SIZE> offHand;

private:
    int selectedSlot_ = 0; // Currently selected hotbar slot (0-8)
};

} // namespace inventory
