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

    // Unified slot indexing used by inventory screens and slot-sync packets:
    // 0-35 main (0-8 hotbar, 9-35 storage), 36-39 armor, 40 off-hand.
    static constexpr int SLOT_COUNT = MAIN_SIZE + ARMOR_SIZE + OFFHAND_SIZE;
    static constexpr int ARMOR_BASE = MAIN_SIZE;
    static constexpr int OFFHAND_INDEX = MAIN_SIZE + ARMOR_SIZE;
    ItemStack getSlotByIndex(int index) const;
    void setSlotByIndex(int index, const ItemStack& stack);

    // Empties every slot (main, armor, off-hand). Used for remote servers,
    // where the server's inventory sync is authoritative.
    void clear();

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
