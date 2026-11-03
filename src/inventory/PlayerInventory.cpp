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

    // Add some basic items to hotbar for testing (TODO: remove when proper item system is implemented)
    // Slot 0: Dirt
    main[0] = ItemStack(1, 64);
    // Slot 1: Stone
    main[1] = ItemStack(2, 64);
    // Slot 2: Wood
    main[2] = ItemStack(3, 64);
    // Slot 3: Diamond pickaxe
    main[3] = ItemStack(4, 1);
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

} // namespace inventory
