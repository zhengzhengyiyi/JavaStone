#include "inventory/PlayerInventory.h"

namespace inventory {

PlayerInventory::PlayerInventory() {
    // Initialize all stacks as empty
    for (auto& stack : main) {
        stack = ItemStack();
    }
    for (auto& stack : armor) {
        stack = ItemStack();
    }
    for (auto& stack : offHand) {
        stack = ItemStack();
    }
    // Starts empty in every mode — singleplayer worlds fill it from saved
    // player data and remote servers from inventory-sync packets.
}

ItemStack PlayerInventory::getMainHandStack() const {
    if (selectedSlot_ >= 0 && selectedSlot_ < HOTBAR_SIZE) {
        return main[selectedSlot_];
    }
    return ItemStack();
}

ItemStack PlayerInventory::getStack(int slot) const {
    if (slot >= 0 && slot < MAIN_SIZE) {
        return main[slot];
    }
    return ItemStack();
}

void PlayerInventory::setStack(int slot, const ItemStack& stack) {
    if (slot >= 0 && slot < MAIN_SIZE) {
        main[slot] = stack;
    }
}

void PlayerInventory::clear() {
    for (auto& stack : main) stack = ItemStack();
    for (auto& stack : armor) stack = ItemStack();
    for (auto& stack : offHand) stack = ItemStack();
    selectedSlot_ = 0;
}

ItemStack PlayerInventory::getSlotByIndex(int index) const {
    if (index >= 0 && index < MAIN_SIZE) return main[index];
    if (index >= ARMOR_BASE && index < ARMOR_BASE + ARMOR_SIZE) return armor[index - ARMOR_BASE];
    if (index == OFFHAND_INDEX) return offHand[0];
    return ItemStack();
}

void PlayerInventory::setSlotByIndex(int index, const ItemStack& stack) {
    if (index >= 0 && index < MAIN_SIZE) {
        main[index] = stack;
    } else if (index >= ARMOR_BASE && index < ARMOR_BASE + ARMOR_SIZE) {
        armor[index - ARMOR_BASE] = stack;
    } else if (index == OFFHAND_INDEX) {
        offHand[0] = stack;
    }
}

} // namespace inventory
