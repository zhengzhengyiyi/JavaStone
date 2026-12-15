// Java ScreenHandler.onSlotClick port for ClickWindowC2SPacket. The
// integrated server keeps authoritative container state; each click runs
// the same transaction logic as vanilla (PICKUP / QUICK_MOVE / SWAP /
// CLONE / THROW / QUICK_CRAFT / PICKUP_ALL) and the result is pushed back
// through ContainerSlotUpdateS2CPacket (slot -1 = cursor stack, matching
// Java's ScreenHandlerSlotUpdateS2CPacket(-1, -1, cursor)).

#include "server/IntegratedServer.h"

#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "world/RecipeManager.h"

#include <algorithm>
#include <array>
#include <set>

namespace server {
namespace {

using inventory::ItemStack;

// Java ScreenHandler Slot equivalent: storage accessors plus the per-slot
// rules (canInsert / canTakeItems / getMaxStackAmount / onTakeItem).
struct ClickSlot {
    std::function<ItemStack()> get;
    std::function<void(const ItemStack&)> set;
    std::function<int(const ItemStack&)> maxAmount =
        [](const ItemStack&) { return 64; };
    std::function<bool(const ItemStack&)> canInsert =
        [](const ItemStack&) { return true; };
    std::function<bool()> canTake = [] { return true; };
    // Java Slot.onTakeItem(player, stack): returns the stack the click
    // logic treats as taken. Crafting/furnace/anvil result slots consume
    // their inputs here.
    std::function<ItemStack(const ItemStack&)> onTakeItem =
        [](const ItemStack& s) { return s; };
};

bool slotHasStack(const ClickSlot& s) { return !s.get().isEmpty(); }

// Java ScreenHandler.canStacksCombine: same item, damage and NBT.
bool stacksCombine(const ItemStack& a, const ItemStack& b) {
    return !a.isEmpty() && !b.isEmpty() && a.item == b.item &&
           itemStackDataEqual(a, b);
}

// Java Slot.takeStack(amount): split `amount` off the top of the stack.
ItemStack takeFromSlot(ClickSlot& s, int amount) {
    const ItemStack cur = s.get();
    if (cur.isEmpty()) return ItemStack{};
    const int n = std::min(amount, cur.count);
    ItemStack taken = cur;
    taken.count = n;
    ItemStack rest = cur;
    rest.count -= n;
    s.set(rest.count > 0 ? rest : ItemStack{});
    return taken;
}

// Java ScreenHandler.canInsertItemIntoSlot(slot, stack, allowOverflow).
bool canInsertItemIntoSlot(const ClickSlot* slot, const ItemStack& stack,
                           bool allowOverflow) {
    if (slot == nullptr || !slotHasStack(*slot)) return true;
    const ItemStack existing = slot->get();
    if (stack.item == existing.item && itemStackDataEqual(stack, existing)) {
        return existing.count + (allowOverflow ? 0 : stack.count) <=
               stack.getMaxCount();
    }
    return false;
}

// Java ScreenHandler.calculateStackSize.
void calculateStackSize(const std::vector<int>& slotIndices, int mode,
                        ItemStack& stack, int stackSize) {
    switch (mode) {
        case 0:
            stack.count =
                stack.count / static_cast<int>(slotIndices.size());
            break;
        case 1:
            stack.count = 1;
            break;
        case 2:
            stack.count = stack.getMaxCount();
            break;
        default:
            break;
    }
    stack.count += stackSize;
}

// Java ScreenHandler.insertItem(stack, start, end, fromLast): merges into
// matching stacks first, then places into the first empty slot that
// accepts the stack. `stack` is consumed as items are placed; returns
// true when at least one item moved (Java's `bl`).
bool insertItem(std::vector<ClickSlot>& slots, ItemStack& stack, int start,
                int end, bool fromLast) {
    bool moved = false;
    int i = fromLast ? end - 1 : start;
    if (!stack.isEmpty() && stack.getMaxCount() > 1) {
        while (!stack.isEmpty() && (fromLast ? i >= start : i < end)) {
            ClickSlot& slot = slots[static_cast<std::size_t>(i)];
            const ItemStack existing = slot.get();
            if (!existing.isEmpty() && stacksCombine(stack, existing)) {
                const int merged = existing.count + stack.count;
                const int max = stack.getMaxCount();
                if (merged <= max) {
                    stack = ItemStack{};
                    ItemStack next = existing;
                    next.count = merged;
                    slot.set(next);
                    moved = true;
                } else if (existing.count < max) {
                    stack.count -= max - existing.count;
                    ItemStack next = existing;
                    next.count = max;
                    slot.set(next);
                    moved = true;
                }
            }
            i += fromLast ? -1 : 1;
        }
    }
    if (!stack.isEmpty()) {
        i = fromLast ? end - 1 : start;
        while (fromLast ? i >= start : i < end) {
            ClickSlot& slot = slots[static_cast<std::size_t>(i)];
            if (!slotHasStack(slot) && slot.canInsert(stack)) {
                const int max = slot.maxAmount(stack);
                if (stack.count > max) {
                    ItemStack part = stack;
                    part.count = max;
                    slot.set(part);
                    stack.count -= max;
                } else {
                    slot.set(stack);
                    stack = ItemStack{};
                }
                moved = true;
                break;
            }
            i += fromLast ? -1 : 1;
        }
    }
    return moved;
}

// Java ScreenHandler.shouldQuickCraftContinue.
bool shouldQuickCraftContinue(int stage, bool creative) {
    return stage == 0 || stage == 1 || (stage == 2 && creative);
}

// Java MobEntity.getPreferredEquipmentSlot mapped onto our model:
// returns -1 = no preferred equipment slot, 0-3 = armor (head..feet,
// matching Item::getArmorSlot), 4 = off-hand (shield).
int preferredEquipSlot(const ItemStack& stack) {
    if (stack.isEmpty()) return -1;
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    if (!def) return -1;
    const std::string& id = def->identifier;
    if (const item::Item* itemObj = inventory::ItemRegistry::itemForId(stack.item)) {
        const int armor = itemObj->getArmorSlot();
        if (armor >= 0 && armor <= 3) return armor;
    }
    // Java: carved pumpkin and skull blocks equip on the head.
    if (id == "minecraft:carved_pumpkin" ||
        (id.size() > 5 && id.compare(id.size() - 5, 5, "_head") == 0) ||
        (id.size() > 6 && id.compare(id.size() - 6, 6, "_skull") == 0)) {
        return 0;
    }
    if (id == "minecraft:shield") return 4;
    return -1;
}

bool isBindingCurse(const ItemStack& stack) {
    return !stack.isEmpty() &&
           enchantment::effectiveLevel(stack, enchantment::BINDING_CURSE) > 0;
}

std::string itemIdentifier(int itemId) {
    const auto* def = inventory::ItemRegistry::byId(itemId);
    return def ? def->identifier : std::string();
}

bool isPotionItemId(int itemId) {
    const std::string id = itemIdentifier(itemId);
    return id == "minecraft:potion" || id == "minecraft:splash_potion" ||
           id == "minecraft:lingering_potion";
}

bool isBucketId(int itemId) {
    const std::string id = itemIdentifier(itemId);
    return id == "minecraft:lava_bucket" || id == "minecraft:water_bucket";
}

std::array<ItemStack, 9> craftTableGridArray(
    const inventory::CraftingInventory& inv) {
    std::array<ItemStack, 9> grid{};
    for (int i = 0; i < 9; ++i)
        grid[static_cast<std::size_t>(i)] = inv.getStack(i);
    return grid;
}

std::array<ItemStack, 4> playerCraftGridArray(
    const inventory::CraftingInventory& inv) {
    std::array<ItemStack, 4> grid{};
    for (int i = 0; i < 4; ++i)
        grid[static_cast<std::size_t>(i)] = inv.getStack(i);
    return grid;
}

// Which container a syncId-1 click targets.
enum class ContainerKind {
    None,
    Chest,
    Hopper,
    CraftingTable,
    Furnace,
    Anvil,
    Brewing,
};

} // namespace

// Java PlayerScreenHandler.transferSlot.
static ItemStack transferSlotPlayer(std::vector<ClickSlot>& slots, int index,
                                    std::vector<ItemStack>& drops) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    ClickSlot& slot = slots[static_cast<std::size_t>(index)];
    if (!slotHasStack(slot)) return {};
    const ItemStack pre = slot.get();
    ItemStack working = pre;
    ItemStack result = pre;
    const int equip = preferredEquipSlot(working);
    bool ok = false;
    if (index == 0) {
        // Crafting result -> player inventory, reverse order.
        ok = insertItem(slots, working, 9, 45, true);
    } else if ((index >= 1 && index < 5) || (index >= 5 && index < 9)) {
        // Craft grid / armor -> inventory.
        ok = insertItem(slots, working, 9, 45, false);
    } else if (equip >= 0 && equip <= 3) {
        // Armor piece -> its (empty) armor slot, else inventory.
        const int target = 5 + equip;
        ok = !slotHasStack(slots[static_cast<std::size_t>(target)])
                 ? insertItem(slots, working, target, target + 1, false)
                 : insertItem(slots, working, 9, 45, false);
    } else if (equip == 4) {
        ok = !slotHasStack(slots[45])
                 ? insertItem(slots, working, 45, 46, false)
                 : insertItem(slots, working, 9, 45, false);
    } else if (index >= 9 && index < 36) {
        ok = insertItem(slots, working, 36, 45, false);
    } else if (index >= 36 && index < 45) {
        ok = insertItem(slots, working, 9, 36, false);
    } else {
        ok = insertItem(slots, working, 9, 45, false);
    }
    if (!ok) return {};
    slot.set(working.isEmpty() ? ItemStack{} : working);
    if (working.count == pre.count) return {};
    const ItemStack taken = slot.onTakeItem(working);
    if (index == 0 && !taken.isEmpty()) drops.push_back(taken);
    return result;
}

// Java GenericContainerScreenHandler.transferSlot (chests, hoppers).
static ItemStack transferSlotGeneric(std::vector<ClickSlot>& slots, int index,
                                     int containerSize) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    ClickSlot& slot = slots[static_cast<std::size_t>(index)];
    if (!slotHasStack(slot)) return {};
    const ItemStack pre = slot.get();
    ItemStack working = pre;
    const bool ok =
        index < containerSize
            ? insertItem(slots, working, containerSize,
                         static_cast<int>(slots.size()), true)
            : insertItem(slots, working, 0, containerSize, false);
    if (!ok) return {};
    slot.set(working.isEmpty() ? ItemStack{} : working);
    return pre;
}

// Java CraftingScreenHandler.transferSlot (crafting table, window:
// 0 result, 1-9 grid, 10-36 storage, 37-45 hotbar).
static ItemStack transferSlotCraftingTable(std::vector<ClickSlot>& slots,
                                           int index,
                                           std::vector<ItemStack>& drops) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    ClickSlot& slot = slots[static_cast<std::size_t>(index)];
    if (!slotHasStack(slot)) return {};
    const ItemStack pre = slot.get();
    ItemStack working = pre;
    bool ok = true;
    if (index == 0) {
        ok = insertItem(slots, working, 10, 46, true);
    } else if (index >= 10 && index < 46) {
        // Java: try the crafting grid first, then storage<->hotbar.
        ok = insertItem(slots, working, 1, 10, false) ||
             (index < 37 ? insertItem(slots, working, 37, 46, false)
                         : insertItem(slots, working, 10, 37, false));
    } else {
        // Grid slots 1-9 -> player inventory.
        ok = insertItem(slots, working, 10, 46, false);
    }
    if (!ok) return {};
    slot.set(working.isEmpty() ? ItemStack{} : working);
    if (working.count == pre.count) return {};
    const ItemStack taken = slot.onTakeItem(working);
    if (index == 0 && !taken.isEmpty()) drops.push_back(taken);
    return pre;
}

// Java AbstractFurnaceScreenHandler.transferSlot.
static ItemStack transferSlotFurnace(std::vector<ClickSlot>& slots, int index,
                                     int furnaceType) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    ClickSlot& slot = slots[static_cast<std::size_t>(index)];
    if (!slotHasStack(slot)) return {};
    const ItemStack pre = slot.get();
    ItemStack working = pre;
    static const ::world::RecipeManager::CookType cookTypes[3] = {
        ::world::RecipeManager::CookType::Smelting,
        ::world::RecipeManager::CookType::Blasting,
        ::world::RecipeManager::CookType::Smoking,
    };
    const auto cookType = cookTypes[std::clamp(furnaceType, 0, 2)];
    bool ok = true;
    if (index == 2) {
        ok = insertItem(slots, working, 3, 39, true);
    } else if (index == 0 || index == 1) {
        ok = insertItem(slots, working, 3, 39, false);
    } else {
        const bool smeltable =
            !working.isEmpty() &&
            ::world::RecipeManager::matchCooking(working.item, cookType)
                .valid;
        const bool fuel = !working.isEmpty() &&
                          (inventory::fuelBurnTimeTicks(working.item) > 0 ||
                           isBucketId(working.item));
        if (smeltable) {
            ok = insertItem(slots, working, 0, 1, false);
        } else if (fuel) {
            ok = insertItem(slots, working, 1, 2, false);
        } else if (index >= 3 && index < 30) {
            ok = insertItem(slots, working, 30, 39, false);
        } else if (index >= 30 && index < 39) {
            ok = insertItem(slots, working, 3, 30, false);
        } else {
            ok = false;
        }
    }
    if (!ok) return {};
    slot.set(working.isEmpty() ? ItemStack{} : working);
    if (working.count == pre.count) return {};
    slot.onTakeItem(working); // furnace output pays storedExperience
    return pre;
}

// Java ForgingScreenHandler.transferSlot (anvil).
static ItemStack transferSlotAnvil(std::vector<ClickSlot>& slots, int index) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    ClickSlot& slot = slots[static_cast<std::size_t>(index)];
    if (!slotHasStack(slot)) return {};
    const ItemStack pre = slot.get();
    ItemStack working = pre;
    bool ok = true;
    if (index == 2) {
        ok = insertItem(slots, working, 3, 39, true);
    } else if (index == 0 || index == 1) {
        ok = insertItem(slots, working, 3, 39, false);
    } else if (index >= 3 && index < 39) {
        // method_30025 is false for the anvil -> both input slots.
        ok = insertItem(slots, working, 0, 2, false);
    } else {
        ok = false;
    }
    if (!ok) return {};
    slot.set(working.isEmpty() ? ItemStack{} : working);
    if (working.count == pre.count) return {};
    slot.onTakeItem(working);
    return pre;
}

// Java BrewingStandScreenHandler.transferSlot, remapped onto our slot
// order (0 ingredient, 1-3 potions, 4 fuel, 5-40 player inventory).
static ItemStack transferSlotBrewing(std::vector<ClickSlot>& slots, int index) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    ClickSlot& slot = slots[static_cast<std::size_t>(index)];
    if (!slotHasStack(slot)) return {};
    const ItemStack pre = slot.get();
    ItemStack working = pre;
    const ItemStack probe = working;
    const bool fuelItem =
        itemIdentifier(probe.item) == "minecraft:blaze_powder";
    const bool abort = [&]() -> bool {
        if (index <= 4) {
            // Container slots -> player inventory (reverse).
            return !insertItem(slots, working, 5, 41, true);
        }
        if (fuelItem) {
            // Java: insertItem(4,5) || (ingredient.canInsert &&
            // !insertItem(3,4)) — aborts bookkeeping even when the fuel
            // insert partially succeeded.
            return insertItem(slots, working, 4, 5, false) ||
                   (slots[0].canInsert(working) &&
                    !insertItem(slots, working, 0, 1, false));
        }
        if (slots[0].canInsert(working)) {
            return !insertItem(slots, working, 0, 1, false);
        }
        if (isPotionItemId(probe.item) && probe.count == 1) {
            return !insertItem(slots, working, 1, 4, false);
        }
        if (index >= 5 && index < 32) {
            return !insertItem(slots, working, 32, 41, false);
        }
        if (index >= 32 && index < 41) {
            return !insertItem(slots, working, 5, 32, false);
        }
        return !insertItem(slots, working, 5, 41, false);
    }();
    // Java returns EMPTY on abort — but insertItem may already have moved
    // items, so write the remainder back before returning.
    if (abort) {
        slot.set(working.isEmpty() ? ItemStack{} : working);
        return {};
    }
    slot.set(working.isEmpty() ? ItemStack{} : working);
    if (working.count == pre.count) return {};
    slot.onTakeItem(working);
    return pre;
}

void IntegratedServer::handleClickWindow(int syncId, int slotIndex,
                                         int button, int actionType) {
    // Java ClickSlotC2SPacket SlotActionType ids.
    constexpr int kPickup = 0, kQuickMove = 1, kSwap = 2, kClone = 3,
                  kThrow = 4, kQuickCraft = 5, kPickupAll = 6;
    const bool creative =
        networkHandler_ && networkHandler_->gameModeId() == 1;

    ContainerKind kind = ContainerKind::None;
    int containerSize = 0;   // first player-inventory window index
    int furnaceType = 0;     // FurnaceData.type for smeltable checks
    std::vector<ClickSlot> slots;

    if (syncId == 0) {
        kind = ContainerKind::None; // player container handled specially
        slots.resize(46);
        // Slot 0: 2x2 crafting result (CraftingResultSlot).
        slots[0].get = [this] { return playerCraftResult_.getStack(0); };
        slots[0].set = [this](const ItemStack& s) {
            playerCraftResult_.setStack(0, s);
        };
        slots[0].canInsert = [](const ItemStack&) { return false; };
        slots[0].onTakeItem = [this](const ItemStack& taken) {
            // Java CraftingResultSlot.onTakeItem: consume the recipe's
            // ingredients and unlock the recipe. CraftingInventory
            // setStack/removeStack fire onContentChanged -> the result
            // slot recomputes itself.
            std::lock_guard<std::mutex> craftLock(craftingMutex_);
            const ::world::CraftingMatch match =
                ::world::RecipeManager::matchCrafting2x2(
                    playerCraftGridArray(playerCraftInput_));
            if (match.valid) {
                for (int g = 0; g < 4; ++g) {
                    // consume[] is indexed in the padded 3x3 space.
                    const int padded = (g / 2) * 3 + (g % 2);
                    const int amount =
                        match.consume[static_cast<std::size_t>(padded)];
                    if (amount > 0)
                        playerCraftInput_.removeStack(g, amount);
                }
                triggerAdvancementRecipeUnlocked(match.recipeId);
            }
            return taken;
        };
        // Slots 1-4: 2x2 crafting grid.
        for (int i = 0; i < 4; ++i) {
            const int g = i;
            slots[1 + i].get = [this, g] {
                std::lock_guard<std::mutex> craftLock(craftingMutex_);
                return playerCraftInput_.getStack(g);
            };
            slots[1 + i].set = [this, g](const ItemStack& s) {
                std::lock_guard<std::mutex> craftLock(craftingMutex_);
                playerCraftInput_.setStack(g, s);
            };
        }
        // Slots 5-8: armor (unified 36-39 = head, chest, legs, feet).
        for (int i = 0; i < 4; ++i) {
            const int armorIdx = i;
            const int unified = 36 + i;
            slots[5 + i].get = [this, unified] {
                return playerInventory_.getSlotByIndex(unified);
            };
            slots[5 + i].set = [this, unified](const ItemStack& s) {
                playerInventory_.setSlotByIndex(unified, s);
            };
            slots[5 + i].maxAmount = [](const ItemStack&) { return 1; };
            slots[5 + i].canInsert = [armorIdx](const ItemStack& s) {
                return preferredEquipSlot(s) == armorIdx;
            };
            // Java ArmorSlot.canTakeItems: binding curse blocks unequip
            // for non-creative players.
            slots[5 + i].canTake = [this, armorIdx, creative]() {
                return creative ||
                       !isBindingCurse(
                           playerInventory_.getSlotByIndex(36 + armorIdx));
            };
        }
        // Slots 9-35 storage (unified 9-35), 36-44 hotbar (unified 0-8),
        // 45 offhand (unified 40).
        for (int i = 9; i <= 44; ++i) {
            const int unified = i <= 35 ? i : i - 36;
            slots[i].get = [this, unified] {
                return playerInventory_.getSlotByIndex(unified);
            };
            slots[i].set = [this, unified](const ItemStack& s) {
                playerInventory_.setSlotByIndex(unified, s);
            };
        }
        slots[45].get = [this] { return playerInventory_.getSlotByIndex(40); };
        slots[45].set = [this](const ItemStack& s) {
            playerInventory_.setSlotByIndex(40, s);
        };
    } else if (syncId == 1) {
        // Resolve which container screen is open (one at a time).
        ContainerKind resolved = ContainerKind::None;
        int containerSlots = 0;
        {
            std::lock_guard<std::mutex> lock(chestMutex_);
            if (openChestKey_) {
                auto it = chests_.find(*openChestKey_);
                containerSlots = it != chests_.end()
                                     ? static_cast<int>(it->second.items.size())
                                     : 27;
                resolved = ContainerKind::Chest;
            }
        }
        if (resolved == ContainerKind::None) {
            std::lock_guard<std::mutex> lock(redstoneInvMutex_);
            if (openHopperKey_) {
                auto it = redstoneInvs_.find(*openHopperKey_);
                containerSlots = it != redstoneInvs_.end()
                                     ? static_cast<int>(it->second.size())
                                     : 5;
                resolved = ContainerKind::Hopper;
            }
        }
        if (resolved == ContainerKind::None && craftingOpen_) {
            resolved = ContainerKind::CraftingTable;
            containerSlots = 10; // result + 9 grid
        }
        if (resolved == ContainerKind::None) {
            std::lock_guard<std::mutex> lock(furnaceMutex_);
            if (openFurnaceKey_) {
                auto it = furnaces_.find(*openFurnaceKey_);
                furnaceType = it != furnaces_.end() ? it->second.type : 0;
                containerSlots = 3;
                resolved = ContainerKind::Furnace;
            }
        }
        if (resolved == ContainerKind::None) {
            std::lock_guard<std::mutex> lock(anvilMutex_);
            if (openAnvilKey_) {
                containerSlots = 3;
                resolved = ContainerKind::Anvil;
            }
        }
        if (resolved == ContainerKind::None) {
            std::lock_guard<std::mutex> lock(brewingMutex_);
            if (openBrewingKey_) {
                containerSlots = 5;
                resolved = ContainerKind::Brewing;
            }
        }
        if (resolved == ContainerKind::None) return; // nothing open

        kind = resolved;
        containerSize = containerSlots;
        slots.resize(static_cast<std::size_t>(containerSlots) + 36);

        if (resolved == ContainerKind::Chest) {
            for (int i = 0; i < containerSlots; ++i) {
                const int idx = i;
                slots[static_cast<std::size_t>(i)].get = [this, idx] {
                    std::lock_guard<std::mutex> lock(chestMutex_);
                    if (!openChestKey_) return ItemStack{};
                    auto it = chests_.find(*openChestKey_);
                    if (it == chests_.end() ||
                        idx >= static_cast<int>(it->second.items.size()))
                        return ItemStack{};
                    return it->second.items[static_cast<std::size_t>(idx)];
                };
                slots[static_cast<std::size_t>(i)].set =
                    [this, idx](const ItemStack& s) {
                        std::lock_guard<std::mutex> lock(chestMutex_);
                        if (!openChestKey_) return;
                        auto it = chests_.find(*openChestKey_);
                        if (it == chests_.end() ||
                            idx >= static_cast<int>(it->second.items.size()))
                            return;
                        it->second.items[static_cast<std::size_t>(idx)] = s;
                    };
            }
        } else if (resolved == ContainerKind::Hopper) {
            for (int i = 0; i < containerSlots; ++i) {
                const int idx = i;
                slots[static_cast<std::size_t>(i)].get = [this, idx] {
                    std::lock_guard<std::mutex> lock(redstoneInvMutex_);
                    if (!openHopperKey_) return ItemStack{};
                    auto it = redstoneInvs_.find(*openHopperKey_);
                    if (it == redstoneInvs_.end() ||
                        idx >= static_cast<int>(it->second.size()))
                        return ItemStack{};
                    return it->second[static_cast<std::size_t>(idx)];
                };
                slots[static_cast<std::size_t>(i)].set =
                    [this, idx](const ItemStack& s) {
                        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
                        if (!openHopperKey_) return;
                        auto it = redstoneInvs_.find(*openHopperKey_);
                        if (it == redstoneInvs_.end() ||
                            idx >= static_cast<int>(it->second.size()))
                            return;
                        it->second[static_cast<std::size_t>(idx)] = s;
                    };
            }
        } else if (resolved == ContainerKind::CraftingTable) {
            slots[0].get = [this] { return craftingResult_.getStack(0); };
            slots[0].set = [this](const ItemStack& s) {
                craftingResult_.setStack(0, s);
            };
            slots[0].canInsert = [](const ItemStack&) { return false; };
            slots[0].onTakeItem = [this](const ItemStack& taken) {
                // Java CraftingResultSlot: consume grid, unlock recipe.
                std::lock_guard<std::mutex> lock(craftingMutex_);
                const ::world::CraftingMatch match =
                    ::world::RecipeManager::matchCrafting(
                        craftTableGridArray(craftingInput_));
                if (match.valid) {
                    for (int g = 0; g < 9; ++g) {
                        const int amount =
                            match.consume[static_cast<std::size_t>(g)];
                        if (amount > 0)
                            craftingInput_.removeStack(g, amount);
                    }
                    triggerAdvancementRecipeUnlocked(match.recipeId);
                }
                return taken;
            };
            for (int i = 0; i < 9; ++i) {
                const int g = i;
                slots[1 + i].get = [this, g] {
                    std::lock_guard<std::mutex> lock(craftingMutex_);
                    return craftingInput_.getStack(g);
                };
                slots[1 + i].set = [this, g](const ItemStack& s) {
                    std::lock_guard<std::mutex> lock(craftingMutex_);
                    craftingInput_.setStack(g, s);
                };
            }
        } else if (resolved == ContainerKind::Furnace) {
            static const ::world::RecipeManager::CookType cookTypes[3] = {
                ::world::RecipeManager::CookType::Smelting,
                ::world::RecipeManager::CookType::Blasting,
                ::world::RecipeManager::CookType::Smoking,
            };
            const auto cookType = cookTypes[std::clamp(furnaceType, 0, 2)];
            for (int i = 0; i < 3; ++i) {
                const int idx = i;
                slots[static_cast<std::size_t>(i)].get = [this, idx] {
                    std::lock_guard<std::mutex> lock(furnaceMutex_);
                    if (!openFurnaceKey_) return ItemStack{};
                    auto it = furnaces_.find(*openFurnaceKey_);
                    if (it == furnaces_.end()) return ItemStack{};
                    return it->second.items[static_cast<std::size_t>(idx)];
                };
                slots[static_cast<std::size_t>(i)].set =
                    [this, idx](const ItemStack& s) {
                        std::lock_guard<std::mutex> lock(furnaceMutex_);
                        if (!openFurnaceKey_) return;
                        auto it = furnaces_.find(*openFurnaceKey_);
                        if (it == furnaces_.end()) return;
                        it->second.items[static_cast<std::size_t>(idx)] = s;
                    };
            }
            // Java FurnaceScreenHandler slot rules.
            slots[0].canInsert = [cookType](const ItemStack& s) {
                return !s.isEmpty() &&
                       ::world::RecipeManager::matchCooking(s.item, cookType)
                           .valid;
            };
            slots[1].canInsert = [](const ItemStack& s) {
                return !s.isEmpty() &&
                       (inventory::fuelBurnTimeTicks(s.item) > 0 ||
                        isBucketId(s.item));
            };
            slots[1].maxAmount = [](const ItemStack& s) {
                return isBucketId(s.item) ? 1 : 64;
            };
            slots[2].canInsert = [](const ItemStack&) { return false; };
            slots[2].onTakeItem = [this](const ItemStack& taken) {
                // Java FurnaceOutputSlot.onCrafted -> dropExperience:
                // pays out the XP banked while smelting.
                std::lock_guard<std::mutex> lock(furnaceMutex_);
                if (openFurnaceKey_) {
                    auto it = furnaces_.find(*openFurnaceKey_);
                    if (it != furnaces_.end() &&
                        it->second.storedExperience > 0.0f) {
                        const float xp = it->second.storedExperience;
                        it->second.storedExperience = 0.0f;
                        addExperience(xp);
                    }
                }
                return taken;
            };
        } else if (resolved == ContainerKind::Anvil) {
            for (int i = 0; i < 3; ++i) {
                const int idx = i;
                slots[static_cast<std::size_t>(i)].get = [this, idx] {
                    std::lock_guard<std::mutex> lock(anvilMutex_);
                    if (!openAnvilKey_) return ItemStack{};
                    auto it = anvils_.find(*openAnvilKey_);
                    if (it == anvils_.end()) return ItemStack{};
                    return idx < 2 ? it->second.inputs[idx]
                                   : it->second.result;
                };
                slots[static_cast<std::size_t>(i)].set =
                    [this, idx](const ItemStack& s) {
                        std::lock_guard<std::mutex> lock(anvilMutex_);
                        if (!openAnvilKey_) return;
                        auto it = anvils_.find(*openAnvilKey_);
                        if (it == anvils_.end()) return;
                        if (idx < 2) it->second.inputs[idx] = s;
                        else it->second.result = s;
                    };
            }
            slots[2].canInsert = [](const ItemStack&) { return false; };
            slots[2].canTake = [this, creative]() {
                std::lock_guard<std::mutex> lock(anvilMutex_);
                if (!openAnvilKey_) return false;
                auto it = anvils_.find(*openAnvilKey_);
                if (it == anvils_.end() || it->second.result.isEmpty())
                    return false;
                // Java AnvilScreenHandler.canTake: creative bypasses cost.
                int level = 0;
                {
                    std::lock_guard<std::mutex> stateLock(playerStateMutex_);
                    level = experienceLevel_;
                }
                return creative || level >= it->second.levelCost;
            };
            slots[2].onTakeItem = [this](const ItemStack& taken) {
                // Java ForgingScreenHandler.onTakeOutput (anvil): charge
                // levels, consume inputs, recompute the result.
                std::lock_guard<std::mutex> lock(anvilMutex_);
                if (openAnvilKey_) {
                    auto it = anvils_.find(*openAnvilKey_);
                    if (it != anvils_.end()) {
                        AnvilData& data = it->second;
                        int level = 0;
                        {
                            std::lock_guard<std::mutex> stateLock(
                                playerStateMutex_);
                            level = experienceLevel_;
                        }
                        if (level >= data.levelCost && data.levelCost > 0)
                            addExperienceLevels(-data.levelCost);
                        if (!data.inputs[0].isEmpty()) {
                            if (data.inputs[0].count > 1)
                                --data.inputs[0].count;
                            else data.inputs[0] = ItemStack{};
                        }
                        const int right =
                            data.rightConsumed > 0 ? data.rightConsumed : 1;
                        if (!data.inputs[1].isEmpty()) {
                            if (data.inputs[1].count > right)
                                data.inputs[1].count -= right;
                            else data.inputs[1] = ItemStack{};
                        }
                        data.result = ItemStack{};
                        updateAnvilResult(data);
                    }
                }
                return taken;
            };
        } else if (resolved == ContainerKind::Brewing) {
            for (int i = 0; i < 5; ++i) {
                const int idx = i;
                slots[static_cast<std::size_t>(i)].get = [this, idx] {
                    std::lock_guard<std::mutex> lock(brewingMutex_);
                    if (!openBrewingKey_) return ItemStack{};
                    auto it = brewingStands_.find(*openBrewingKey_);
                    if (it == brewingStands_.end()) return ItemStack{};
                    return it->second.items[static_cast<std::size_t>(idx)];
                };
                slots[static_cast<std::size_t>(i)].set =
                    [this, idx](const ItemStack& s) {
                        std::lock_guard<std::mutex> lock(brewingMutex_);
                        if (!openBrewingKey_) return;
                        auto it = brewingStands_.find(*openBrewingKey_);
                        if (it == brewingStands_.end()) return;
                        it->second.items[static_cast<std::size_t>(idx)] = s;
                    };
            }
            // Our slot order: 0 ingredient, 1-3 potions, 4 blaze fuel.
            slots[0].canInsert = [](const ItemStack& s) {
                if (s.isEmpty()) return false;
                const std::string id = itemIdentifier(s.item);
                return id == "minecraft:nether_wart" ||
                       id == "minecraft:redstone" ||
                       id == "minecraft:glowstone_dust" ||
                       id == "minecraft:gunpowder" ||
                       id == "minecraft:dragon_breath" ||
                       id == "minecraft:fermented_spider_eye" ||
                       id == "minecraft:sugar" ||
                       id == "minecraft:spider_eye" ||
                       id == "minecraft:magma_cream" ||
                       id == "minecraft:blaze_powder" ||
                       id == "minecraft:rabbit_foot" ||
                       id == "minecraft:pufferfish" ||
                       id == "minecraft:golden_carrot" ||
                       id == "minecraft:turtle_shell" ||
                       id == "minecraft:phantom_membrane" ||
                       id == "minecraft:glistering_melon_slice";
            };
            for (int i = 1; i <= 3; ++i) {
                slots[static_cast<std::size_t>(i)].canInsert =
                    [](const ItemStack& s) { return isPotionItemId(s.item); };
            }
            slots[4].canInsert = [](const ItemStack& s) {
                return !s.isEmpty() &&
                       itemIdentifier(s.item) == "minecraft:blaze_powder";
            };
        }

        // Player-inventory region of the window: 27 storage then 9
        // hotbar, mapping onto unified indices 9-35 and 0-8.
        for (int i = containerSize; i < static_cast<int>(slots.size()); ++i) {
            const int rel = i - containerSize;
            const int unified = rel < 27 ? 9 + rel : rel - 27;
            slots[static_cast<std::size_t>(i)].get = [this, unified] {
                return playerInventory_.getSlotByIndex(unified);
            };
            slots[static_cast<std::size_t>(i)].set =
                [this, unified](const ItemStack& s) {
                    playerInventory_.setSlotByIndex(unified, s);
                };
        }
    } else {
        return; // unknown syncId
    }

    if (slotIndex < -999 ||
        slotIndex >= static_cast<int>(slots.size())) {
        return; // Java bounds-checks the slot index
    }

    std::vector<ItemStack> pendingDrops;
    const bool spectator =
        networkHandler_ && networkHandler_->gameModeId() == 3;

    {
        std::lock_guard<std::mutex> invLock(inventoryMutex_);

        auto endQuickCraft = [&] {
            quickCraftButton_ = 0;
            quickCraftSlotIndices_.clear();
        };

        if (spectator) {
            // Java: spectators get a full resync, clicks are ignored.
        } else if (actionType == kQuickCraft) {
            const int prevButton = quickCraftButton_;
            quickCraftButton_ = button & 3;
            if ((prevButton != 1 || quickCraftButton_ != 2) &&
                prevButton != quickCraftButton_) {
                endQuickCraft();
            } else if (cursorStack_.isEmpty()) {
                endQuickCraft();
            } else if (quickCraftButton_ == 0) {
                quickCraftStage_ = (button >> 2) & 3;
                if (shouldQuickCraftContinue(quickCraftStage_, creative)) {
                    quickCraftButton_ = 1;
                    quickCraftSlotIndices_.clear();
                } else {
                    endQuickCraft();
                }
            } else if (quickCraftButton_ == 1) {
                if (slotIndex >= 0 &&
                    slotIndex < static_cast<int>(slots.size())) {
                    ClickSlot& slot =
                        slots[static_cast<std::size_t>(slotIndex)];
                    const ItemStack held = cursorStack_;
                    if (canInsertItemIntoSlot(&slot, held, true) &&
                        slot.canInsert(held) &&
                        (quickCraftStage_ == 2 ||
                         held.count > static_cast<int>(
                                           quickCraftSlotIndices_.size())) &&
                        std::find(quickCraftSlotIndices_.begin(),
                                  quickCraftSlotIndices_.end(),
                                  slotIndex) ==
                            quickCraftSlotIndices_.end()) {
                        quickCraftSlotIndices_.push_back(slotIndex);
                    }
                }
            } else if (quickCraftButton_ == 2) {
                if (!quickCraftSlotIndices_.empty()) {
                    ItemStack distribute = cursorStack_;
                    int remaining = distribute.count;
                    for (int idx : quickCraftSlotIndices_) {
                        if (idx < 0 ||
                            idx >= static_cast<int>(slots.size())) {
                            continue;
                        }
                        ClickSlot& slot =
                            slots[static_cast<std::size_t>(idx)];
                        const ItemStack held = cursorStack_;
                        if (!canInsertItemIntoSlot(&slot, held, true) ||
                            !slot.canInsert(held) ||
                            (quickCraftStage_ != 2 &&
                             held.count < static_cast<int>(
                                              quickCraftSlotIndices_
                                                  .size()))) {
                            continue;
                        }
                        ItemStack share = distribute;
                        const int existing =
                            slotHasStack(slot) ? slot.get().count : 0;
                        calculateStackSize(quickCraftSlotIndices_,
                                           quickCraftStage_, share,
                                           existing);
                        const int cap =
                            std::min(share.getMaxCount(),
                                     slot.maxAmount(share));
                        if (share.count > cap) share.count = cap;
                        remaining -= share.count - existing;
                        slot.set(share);
                    }
                    distribute.count = remaining;
                    cursorStack_ = distribute;
                }
                endQuickCraft();
            } else {
                endQuickCraft();
            }
        } else if (quickCraftButton_ != 0) {
            endQuickCraft();
        } else if ((actionType == kPickup || actionType == kQuickMove) &&
                   (button == 0 || button == 1)) {
            if (slotIndex == -999) {
                // Java: click outside the window drops the cursor stack.
                if (!cursorStack_.isEmpty()) {
                    if (button == 0) {
                        pendingDrops.push_back(cursorStack_);
                        cursorStack_ = ItemStack{};
                    } else {
                        ItemStack one = cursorStack_;
                        one.count = 1;
                        cursorStack_.count -= 1;
                        if (cursorStack_.count <= 0)
                            cursorStack_ = ItemStack{};
                        pendingDrops.push_back(one);
                    }
                }
            } else if (actionType == kQuickMove) {
                if (slotIndex >= 0 &&
                    slotIndex < static_cast<int>(slots.size())) {
                    ClickSlot& slot =
                        slots[static_cast<std::size_t>(slotIndex)];
                    if (slot.canTake()) {
                        // Java: transferSlot repeats while the slot still
                        // holds a stack of the same item.
                        auto doTransfer = [&]() -> ItemStack {
                            switch (kind) {
                                case ContainerKind::None:
                                    return transferSlotPlayer(slots, slotIndex,
                                                              pendingDrops);
                                case ContainerKind::CraftingTable:
                                    return transferSlotCraftingTable(
                                        slots, slotIndex, pendingDrops);
                                case ContainerKind::Furnace:
                                    return transferSlotFurnace(slots, slotIndex,
                                                                furnaceType);
                                case ContainerKind::Anvil:
                                    return transferSlotAnvil(slots, slotIndex);
                                case ContainerKind::Brewing:
                                    return transferSlotBrewing(slots, slotIndex);
                                default:
                                    return transferSlotGeneric(slots, slotIndex,
                                                                containerSize);
                            }
                        };
                        ItemStack moved = doTransfer();
                        while (!moved.isEmpty()) {
                            const ItemStack cur = slot.get();
                            if (cur.isEmpty() || cur.item != moved.item)
                                break;
                            moved = doTransfer();
                        }
                    }
                }
            } else {
                // PICKUP
                if (slotIndex >= 0 &&
                    slotIndex < static_cast<int>(slots.size())) {
                    ClickSlot& slot =
                        slots[static_cast<std::size_t>(slotIndex)];
                    const ItemStack slotStack = slot.get();
                    ItemStack held = cursorStack_;
                    if (slotStack.isEmpty()) {
                        if (!held.isEmpty() && slot.canInsert(held)) {
                            int n = button == 0 ? held.count : 1;
                            n = std::min(n, slot.maxAmount(held));
                            ItemStack part = held;
                            part.count = n;
                            held.count -= n;
                            if (held.count <= 0) held = ItemStack{};
                            slot.set(part);
                            cursorStack_ = held;
                        }
                    } else if (slot.canTake()) {
                        if (held.isEmpty()) {
                            // Pick up (all or half).
                            const int n =
                                button == 0
                                    ? slotStack.count
                                    : (slotStack.count + 1) / 2;
                            cursorStack_ = takeFromSlot(slot, n);
                            slot.onTakeItem(cursorStack_);
                        } else if (slot.canInsert(held)) {
                            if (stacksCombine(slotStack, held)) {
                                // Merge held into the slot stack.
                                int n = button == 0 ? held.count : 1;
                                n = std::min(
                                    n,
                                    std::min(slot.maxAmount(held) -
                                                 slotStack.count,
                                         held.getMaxCount() -
                                             slotStack.count));
                                if (n > 0) {
                                    held.count -= n;
                                    if (held.count <= 0) held = ItemStack{};
                                    ItemStack cur = slot.get();
                                    cur.count += n;
                                    slot.set(cur);
                                    cursorStack_ = held;
                                }
                            } else if (held.count <= slot.maxAmount(held)) {
                                // Swap cursor and slot contents.
                                slot.set(held);
                                cursorStack_ = slotStack;
                            }
                        } else if (held.getMaxCount() > 1 &&
                                   stacksCombine(slotStack, held) &&
                                   !slotStack.isEmpty() &&
                                   slotStack.count + held.count <=
                                       held.getMaxCount()) {
                            // Java: top up the cursor from the slot, then
                            // take the slot stack back onto the cursor.
                            const int n = slotStack.count;
                            held.count += n;
                            takeFromSlot(slot, n);
                            cursorStack_ = held;
                            slot.onTakeItem(cursorStack_);
                        }
                    }
                }
            }
        } else if (actionType == kSwap) {
            // Java SlotActionType.SWAP: swap the slot with hotbar `button`.
            if (slotIndex >= 0 &&
                slotIndex < static_cast<int>(slots.size()) && button >= 0 &&
                button < 9) {
                ClickSlot& slot =
                    slots[static_cast<std::size_t>(slotIndex)];
                const int hotbarUnified = button; // unified 0-8 = hotbar
                ItemStack hotbarStack =
                    playerInventory_.getSlotByIndex(hotbarUnified);
                const ItemStack slotStack = slot.get();
                if (!hotbarStack.isEmpty() || !slotStack.isEmpty()) {
                    if (hotbarStack.isEmpty()) {
                        if (slot.canTake()) {
                            playerInventory_.setSlotByIndex(hotbarUnified,
                                                            slotStack);
                            takeFromSlot(slot, slotStack.count);
                            slot.onTakeItem(slotStack);
                        }
                    } else if (slotStack.isEmpty()) {
                        if (slot.canInsert(hotbarStack)) {
                            const int max = slot.maxAmount(hotbarStack);
                            if (hotbarStack.count > max) {
                                ItemStack part = hotbarStack;
                                part.count = max;
                                slot.set(part);
                                hotbarStack.count -= max;
                                playerInventory_.setSlotByIndex(hotbarUnified,
                                                                hotbarStack);
                            } else {
                                slot.set(hotbarStack);
                                playerInventory_.setSlotByIndex(
                                    hotbarUnified, ItemStack{});
                            }
                        }
                    } else if (slot.canTake() && slot.canInsert(hotbarStack)) {
                        const int max = slot.maxAmount(hotbarStack);
                        if (hotbarStack.count > max) {
                            ItemStack part = hotbarStack;
                            part.count = max;
                            slot.set(part);
                            hotbarStack.count -= max;
                            slot.onTakeItem(slotStack);
                            // Java playerInventory.insertStack + drop.
                            ItemStack leftover = slotStack;
                            const int invStart =
                                kind == ContainerKind::None ? 9 : containerSize;
                            const int invEnd =
                                static_cast<int>(slots.size());
                            insertItem(slots, leftover, invStart, invEnd,
                                       false);
                            if (!leftover.isEmpty())
                                pendingDrops.push_back(leftover);
                            playerInventory_.setSlotByIndex(hotbarUnified,
                                                            hotbarStack);
                        } else {
                            slot.set(hotbarStack);
                            playerInventory_.setSlotByIndex(hotbarUnified,
                                                            slotStack);
                            slot.onTakeItem(slotStack);
                        }
                    }
                }
            }
        } else if (actionType == kClone && creative &&
                   cursorStack_.isEmpty() && slotIndex >= 0 &&
                   slotIndex < static_cast<int>(slots.size())) {
            ClickSlot& slot = slots[static_cast<std::size_t>(slotIndex)];
            if (slotHasStack(slot)) {
                ItemStack clone = slot.get();
                clone.count = clone.getMaxCount();
                cursorStack_ = clone;
            }
        } else if (actionType == kThrow && cursorStack_.isEmpty() &&
                   slotIndex >= 0 &&
                   slotIndex < static_cast<int>(slots.size())) {
            ClickSlot& slot = slots[static_cast<std::size_t>(slotIndex)];
            if (slotHasStack(slot) && slot.canTake()) {
                const int n = button == 0 ? 1 : slot.get().count;
                ItemStack thrown = takeFromSlot(slot, n);
                slot.onTakeItem(thrown);
                pendingDrops.push_back(thrown);
            }
        } else if (actionType == kPickupAll && slotIndex >= 0 &&
                   slotIndex < static_cast<int>(slots.size())) {
            ClickSlot& slot = slots[static_cast<std::size_t>(slotIndex)];
            ItemStack held = cursorStack_;
            const bool slotTakeable =
                slotHasStack(slot) && slot.canTake();
            if (!held.isEmpty() && !slotTakeable) {
                int l = button == 0 ? 0 : static_cast<int>(slots.size()) - 1;
                int o = button == 0 ? 1 : -1;
                for (int pass = 0; pass < 2; ++pass) {
                    for (int q = l;
                         q >= 0 && q < static_cast<int>(slots.size()) &&
                         held.count < held.getMaxCount();
                         q += o) {
                        ClickSlot& s4 = slots[static_cast<std::size_t>(q)];
                        if (!slotHasStack(s4) ||
                            !canInsertItemIntoSlot(&s4, held, true) ||
                            !s4.canTake() ||
                            (pass == 0 &&
                             s4.get().count == s4.get().getMaxCount())) {
                            continue;
                        }
                        const int n = std::min(
                            held.getMaxCount() - held.count,
                            s4.get().count);
                        ItemStack taken = takeFromSlot(s4, n);
                        held.count += n;
                        if (taken.isEmpty()) s4.set(ItemStack{});
                        s4.onTakeItem(taken);
                    }
                }
                cursorStack_ = held;
            }
        }
    }

    // Spawn deferred drops (item entities) — after the inventory lock.
    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> stateLock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    for (const auto& drop : pendingDrops) {
        if (!drop.isEmpty())
            dropItemStack(drop.item, drop.count, px, py + 0.5, pz);
    }

    if (syncId == 0) {
        // Player container: unified-slot diff sync plus the craft
        // pseudo-slots (41 result, 42-45 grid) and the cursor.
        sendInventorySync();
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            std::array<ItemStack, 5> craft{};
            {
                std::lock_guard<std::mutex> craftLock(craftingMutex_);
                craft[0] = playerCraftResult_.getStack(0);
                for (int g = 0; g < 4; ++g)
                    craft[1 + g] = playerCraftInput_.getStack(g);
            }
            for (int i = 0; i < 5; ++i) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::
                        ContainerSlotUpdateS2CPacket>();
                packet->syncId = 0;
                packet->slot =
                    inventory::PlayerInventory::SLOT_COUNT + i;
                packet->stack = craft[static_cast<std::size_t>(i)];
                networkHandler_->sendPacket(packet);
            }
            auto cursorPacket = std::make_shared<
                ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            cursorPacket->syncId = 0;
            cursorPacket->slot = -1;
            cursorPacket->stack = cursorStack_;
            networkHandler_->sendPacket(cursorPacket);
        }
    } else {
        // Open container: push every window slot plus the cursor (Java
        // sendContentUpdates sends only dirty slots; all is simpler and
        // always correct).
        std::vector<ItemStack> windowStacks(slots.size());
        for (std::size_t i = 0; i < slots.size(); ++i)
            windowStacks[i] = slots[i].get();
        ItemStack cursor;
        {
            std::lock_guard<std::mutex> invLock2(inventoryMutex_);
            cursor = cursorStack_;
        }
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            for (std::size_t i = 0; i < windowStacks.size(); ++i) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::
                        ContainerSlotUpdateS2CPacket>();
                packet->syncId = syncId;
                packet->slot = static_cast<int>(i);
                packet->stack = windowStacks[i];
                networkHandler_->sendPacket(packet);
            }
            auto cursorPacket = std::make_shared<
                ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            cursorPacket->syncId = syncId;
            cursorPacket->slot = -1;
            cursorPacket->stack = cursor;
            networkHandler_->sendPacket(cursorPacket);
        }
    }
}

} // namespace server
