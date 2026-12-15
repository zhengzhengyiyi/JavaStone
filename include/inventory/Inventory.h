#pragma once

#include "inventory/ItemStack.h"

#include <set>

namespace entity { class PlayerEntity; }

namespace inventory {

/**
 * Java net.minecraft.inventory.Inventory (extends Clearable). The common
 * read/write contract every item container implements: fixed slot count,
 * stack access, dirty notification and player-use checks. Item identity
 * is our int item id — Java's Item parameter maps to it directly.
 */
class Inventory {
public:
    virtual ~Inventory() = default;

    virtual int size() const = 0;
    virtual bool isEmpty() const = 0;
    virtual ItemStack getStack(int slot) const = 0;
    // Java removeStack(slot, amount): split `amount` off the stack and
    // notify via the implementor's handler when something was taken.
    virtual ItemStack removeStack(int slot, int amount) = 0;
    // Java removeStack(slot): take the whole stack.
    virtual ItemStack removeStack(int slot) = 0;
    virtual void setStack(int slot, const ItemStack& stack) = 0;

    // Java getMaxCountPerStack default.
    virtual int getMaxCountPerStack() const { return 64; }

    // Java markDirty — implementors notify listeners; base is a no-op.
    virtual void markDirty() {}

    // Java canPlayerUse(PlayerEntity) — always true for our containers.
    virtual bool canPlayerUse(const entity::PlayerEntity*) const = 0;

    // Java Clearable.clear.
    virtual void clear() = 0;

    // ---- Java default methods ----

    virtual void onOpen(const entity::PlayerEntity*) {}
    virtual void onClose(const entity::PlayerEntity*) {}
    virtual bool isValid(int slot, const ItemStack& stack) const {
        (void)slot; (void)stack;
        return true;
    }

    // Java count(Item): total count of one item id across all slots.
    int count(int itemId) const {
        int total = 0;
        for (int i = 0; i < size(); ++i) {
            const ItemStack& stack = getStack(i);
            if (stack.item == itemId) total += stack.count;
        }
        return total;
    }

    // Java containsAny(Set<Item>): true when any slot holds one of the
    // given item ids with a positive count.
    bool containsAny(const std::set<int>& itemIds) const {
        for (int i = 0; i < size(); ++i) {
            const ItemStack& stack = getStack(i);
            if (itemIds.count(stack.item) && stack.count > 0) return true;
        }
        return false;
    }
};

} // namespace inventory
