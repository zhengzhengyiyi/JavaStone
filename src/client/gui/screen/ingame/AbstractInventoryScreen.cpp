#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "client/MapTextureCache.h"
#include "client/ItemCooldowns.h"
#include "inventory/ItemRegistry.h"
#include "item/Item.h"
#include "item/Potion.h"
#include "item/PotionUtil.h"
#include "enchantment/Enchantment.h"
#include "util/text/TranslationStorage.h"
#include "render/Window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <GLFW/glfw3.h>

namespace Client::Gui::Screens::InGame {

namespace {

constexpr int SLOT_PITCH = 18; // container pixels, like Minecraft's 18px slots

// ItemStack.areItemsEqual + NBT equality: two stacks "match" for merge/
// pickup purposes only when id, damage and all stack extras agree —
// two enchanted books with different StoredEnchantments must not merge.
bool stacksEquivalent(const inventory::ItemStack& a,
                      const inventory::ItemStack& b) {
    return inventory::itemStackDataEqual(a, b);
}

} // namespace

AbstractInventoryScreen::AbstractInventoryScreen(
    std::string title,
    std::shared_ptr<inventory::PlayerInventory> inventory,
    SlotChangedCallback onSlotChanged,
    CloseCallback onClose,
    bool creative,
    SlotClickCallback onSlotClick,
    DropStackCallback onDropStack)
    : Screen(std::move(title))
    , inventory_(std::move(inventory))
    , onSlotChanged_(std::move(onSlotChanged))
    , onClose_(std::move(onClose))
    , onSlotClick_(std::move(onSlotClick))
    , onDropStack_(std::move(onDropStack))
    , creative_(creative) {
}

int AbstractInventoryScreen::panelHeight() const {
    return 166;
}

std::vector<AbstractInventoryScreen::SlotRect> AbstractInventoryScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(inventory::PlayerInventory::SLOT_COUNT);
    // Armor column (head, chest, legs, feet) on the left.
    for (int i = 0; i < inventory::PlayerInventory::ARMOR_SIZE; ++i) {
        slots.push_back({inventory::PlayerInventory::ARMOR_BASE + i, 0, 8, 8 + i * SLOT_PITCH});
    }
    // Off-hand slot.
    slots.push_back({inventory::PlayerInventory::OFFHAND_INDEX, 0, 77, 62});
    // 27-slot storage grid.
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 9; ++col) {
            slots.push_back({9 + row * 9 + col, 0, 8 + col * SLOT_PITCH, 84 + row * SLOT_PITCH});
        }
    }
    // Hotbar (PlayerContainer: y = 142).
    for (int i = 0; i < inventory::PlayerInventory::HOTBAR_SIZE; ++i) {
        slots.push_back({i, 0, 8 + i * SLOT_PITCH, 142});
    }
    return slots;
}

void AbstractInventoryScreen::init(int width, int height) {
    Screen::init(width, height);
    scale_ = guiScale();
    panelW_ = panelWidth();
    panelX_ = (width - panelW_ * scale_) / 2;
    panelY_ = (height - panelHeight() * scale_) / 2;
    slots_ = buildSlots();
}

int AbstractInventoryScreen::slotAt(double mouseX, double mouseY) const {
    const int pitch = SLOT_PITCH * scale_;
    for (int i = 0; i < static_cast<int>(slots_.size()); ++i) {
        const int x = panelX_ + slots_[i].x * scale_;
        const int y = panelY_ + slots_[i].y * scale_;
        if (mouseX >= x && mouseX < x + pitch && mouseY >= y && mouseY < y + pitch) return i;
    }
    return -1;
}

inventory::ItemStack AbstractInventoryScreen::stackForSlot(const SlotRect& slot) const {
    if (slot.slotIndex >= 0) return getSlotStack(slot.slotIndex);
    if (!slot.creativeStack.isEmpty()) return slot.creativeStack;
    return inventory::ItemStack(slot.itemId, 64);
}

inventory::ItemStack AbstractInventoryScreen::getSlotStack(int slotIndex) const {
    return inventory_->getSlotByIndex(slotIndex);
}

void AbstractInventoryScreen::setSlotStack(int slotIndex,
                                           const inventory::ItemStack& stack) {
    inventory_->setSlotByIndex(slotIndex, stack);
}

void AbstractInventoryScreen::syncSlot(int slotIndex) {
    if (onSlotChanged_ && slotIndex >= 0) {
        onSlotChanged_(slotIndex, getSlotStack(slotIndex));
    }
}

void AbstractInventoryScreen::quickMoveSlot(int /*slotIndex*/) {}

bool AbstractInventoryScreen::quickMoveEquipment(int slotIndex) {
    if (!hasArmorSlots() || slotIndex < 0) return false;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return false;
    // Worn armor/offhand shift-clicked -> back into the inventory, like
    // Java's transferSlot armor/offhand branches (insertItem 9-45).
    if (slotIndex >= inventory::PlayerInventory::ARMOR_BASE &&
        slotIndex <= inventory::PlayerInventory::OFFHAND_INDEX) {
        const auto leftover =
            moveStackToSlots(stack, 0, inventory::PlayerInventory::ARMOR_BASE);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return true;
    }
    if (slotIndex >= inventory::PlayerInventory::ARMOR_BASE) return false;
    // Armor piece in the inventory -> its slot, but only when empty —
    // Java checks !slot.hasStack() before the equipment insert.
    const int armorIdx = armorSlotForItemId(stack.item);
    if (armorIdx < 0) return false;
    const int target = inventory::PlayerInventory::ARMOR_BASE + armorIdx;
    if (!getSlotStack(target).isEmpty()) return false;
    setSlotStack(target, stack);
    setSlotStack(slotIndex, inventory::ItemStack());
    syncSlot(target);
    syncSlot(slotIndex);
    return true;
}

inventory::ItemStack AbstractInventoryScreen::moveStackToSlots(
    inventory::ItemStack stack, int begin, int end) {
    if (stack.isEmpty() || begin >= end) return stack;
    const int maxStack = stack.getMaxCount();
    // Pass 0 merges into same-item stacks, pass 1 fills empty slots —
    // like Java's ScreenHandler.quickMoveStack insertItem order.
    for (int pass = 0; pass < 2 && !stack.isEmpty(); ++pass) {
        for (int i = begin; i < end && !stack.isEmpty(); ++i) {
            const inventory::ItemStack cur = getSlotStack(i);
            const bool merge = pass == 0 && !cur.isEmpty() &&
                stacksEquivalent(cur, stack) && cur.count < maxStack;
            const bool empty = pass == 1 && cur.isEmpty();
            if (!merge && !empty) continue;
            const int room = merge ? maxStack - cur.count : maxStack;
            const int moved = std::min(room, stack.count);
            // Copy the full stack — enchants, book pages, custom name and
            // map id must survive the move, not just id/damage.
            inventory::ItemStack next = merge ? cur : stack;
            next.count = merge ? cur.count + moved : moved;
            setSlotStack(i, next);
            syncSlot(i);
            stack.count -= moved;
        }
    }
    if (stack.count <= 0) stack = inventory::ItemStack();
    return stack;
}

void AbstractInventoryScreen::activateSlot(int viewIndex, int button) {
    if (viewIndex < 0 || viewIndex >= static_cast<int>(slots_.size())) return;
    SlotRect& slot = slots_[viewIndex];

    // Creative source slot: pick up an infinite stack.
    if (slot.slotIndex < 0) {
        inventory::ItemStack give = stackForSlot(slot);
        const int maxCount = give.getMaxCount();
        give.count = std::min(button == 1 ? 1 : 64, maxCount);
        if (give.count <= 0) give.count = 1;
        if (cursorStack_.isEmpty()) {
            cursorStack_ = give;
        } else if (stacksEquivalent(cursorStack_, give)) {
            cursorStack_.count = maxCount;
        } else {
            // Different item/NBT on the cursor: creative source slots are
            // infinite templates, so the held stack is simply replaced —
            // Java's CreativeInventoryScreen swaps cursor and slot the
            // same way (the old cursor stack has nowhere to go back to).
            cursorStack_ = give;
        }
        return;
    }

    const int idx = slot.slotIndex;
    const inventory::ItemStack current = getSlotStack(idx);
    const bool rightClick = button == 1;

    // Java: armor slots only accept the matching armor piece.
    const int armorIdx = idx - inventory::PlayerInventory::ARMOR_BASE;
    const bool isArmorSlot = hasArmorSlots() && armorIdx >= 0 &&
        armorIdx < inventory::PlayerInventory::ARMOR_SIZE;
    if (isArmorSlot && !cursorStack_.isEmpty() &&
        armorSlotForItemId(cursorStack_.item) != armorIdx) {
        return;
    }

    if (!rightClick) {
        if (cursorStack_.isEmpty()) {
            if (!current.isEmpty()) {
                cursorStack_ = current;
                setSlotStack(idx, inventory::ItemStack());
                syncSlot(idx);
            }
        } else if (current.isEmpty() || (stacksEquivalent(current, cursorStack_) &&
                   current.count < current.getMaxCount())) {
            const int maxStack = cursorStack_.getMaxCount();
            const int moved = current.isEmpty()
                ? std::min(cursorStack_.count, maxStack)
                : std::min(maxStack - current.count, cursorStack_.count);
            // Full-stack copy keeps enchants/book data on the placed stack.
            inventory::ItemStack next = current.isEmpty() ? cursorStack_ : current;
            next.count = current.isEmpty() ? moved : next.count + moved;
            cursorStack_.count -= moved;
            if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
            setSlotStack(idx, next);
            syncSlot(idx);
        } else {
            setSlotStack(idx, cursorStack_);
            cursorStack_ = current;
            syncSlot(idx);
        }
        return;
    }

    // Right click: pick up half, or place a single item.
    if (cursorStack_.isEmpty()) {
        if (!current.isEmpty()) {
            const int taken = (current.count + 1) / 2;
            inventory::ItemStack take = current;
            take.count = taken;
            cursorStack_ = take;
            inventory::ItemStack next = current;
            next.count -= taken;
            setSlotStack(idx, next);
            syncSlot(idx);
        }
    } else if (current.isEmpty() || (stacksEquivalent(current, cursorStack_) &&
               current.count < current.getMaxCount())) {
        inventory::ItemStack next = current.isEmpty() ? cursorStack_ : current;
        next.count = current.isEmpty() ? 1 : next.count + 1;
        cursorStack_.count -= 1;
        if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
        setSlotStack(idx, next);
        syncSlot(idx);
    }
}

// Java ArmorItem.getSlotType: which armor slot (0-3) an item equips into.
int AbstractInventoryScreen::armorSlotForItemId(int itemId) {
    if (const item::Item* itemObj = inventory::ItemRegistry::itemForId(itemId)) {
        return itemObj->getArmorSlot();
    }
    return -1;
}

bool AbstractInventoryScreen::canDragInsertSlot(int slotIndex) const {
    return slotIndex >= 0;
}

bool AbstractInventoryScreen::canDragAcceptSlot(int slotIndex) const {
    if (!canDragInsertSlot(slotIndex)) return false;
    const inventory::ItemStack current = getSlotStack(slotIndex);
    return current.isEmpty() || stacksEquivalent(current, cursorStack_);
}

void AbstractInventoryScreen::dropFromCursor(int count) {
    if (cursorStack_.isEmpty() || count <= 0) return;
    inventory::ItemStack drop = cursorStack_;
    drop.count = std::min(count, cursorStack_.count);
    cursorStack_.count -= drop.count;
    if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
    if (onDropStack_) onDropStack_(drop);
}

void AbstractInventoryScreen::performClick(int viewIndex, int button,
                                           bool forcePickup) {
    // Java ScreenHandler.onSlotClick mapping: middle-click clones (creative),
    // shift-click quick-moves, everything else is a pickup.
    int actionType = 0; // PICKUP
    int clickButton = button;
    if (!forcePickup) {
        if (button == 2) {
            actionType = 3; // CLONE
            clickButton = 0;
        } else if (Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT) ||
                   Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_SHIFT)) {
            actionType = 1; // QUICK_MOVE
            clickButton = 0;
        }
    }
    // Server-authoritative clicks (Java protocol) skip local prediction for
    // non-pickup actions — the server owns the result and corrects via slot
    // syncs; predicting them locally would desync the inventory.
    const bool serverAuthoritative = onSlotClick_ && actionType != 0;
    if (!serverAuthoritative) {
        if (actionType == 1 && viewIndex >= 0 &&
            viewIndex < static_cast<int>(slots_.size()) &&
            slots_[viewIndex].slotIndex >= 0) {
            // Private protocol: shift+click quick-moves between the
            // container and player-inventory regions locally.
            quickMoveSlot(slots_[viewIndex].slotIndex);
        } else {
            activateSlot(viewIndex, button);
        }
    }
    if (onSlotClick_ && viewIndex < static_cast<int>(slots_.size())) {
        // viewIndex == -1 is Java's slot -999: a click outside every slot
        // drops the carried stack (PICKUP) — ClickWindow carries it too.
        const int internalSlot = viewIndex < 0
            ? -999
            : slots_[static_cast<std::size_t>(viewIndex)].slotIndex;
        if (internalSlot >= -999) {
            // Java ClickWindowC2SPacket carries the CURSOR stack after the click.
            onSlotClick_(internalSlot, clickButton, actionType, cursorStack_);
        }
    }
}

bool AbstractInventoryScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (dragActive_) return true; // swallow presses while a drag is armed
    const int viewIndex = slotAt(mouseX, mouseY);
    hoveredViewIndex_ = viewIndex;
    // Java ScreenHandler slot -999: clicking anywhere outside a slot
    // drops the carried stack — the whole stack on left click, a single
    // item on right click. Private protocol only; the Java protocol
    // path reports slot clicks through onSlotClick_ instead.
    if (viewIndex < 0 && !cursorStack_.isEmpty() && !onSlotClick_ &&
        onDropStack_ && (button == 0 || button == 1)) {
        dropFromCursor(button == 0 ? cursorStack_.count : 1);
        return true;
    }
    // Java HandledScreen.mouseClicked: pressing a slot while the cursor
    // holds a stack arms a quick-craft drag instead of clicking — the
    // press resolves on release (normal PICKUP when no slot was dragged
    // over, QUICK_CRAFT distribution otherwise).
    if (!cursorStack_.isEmpty() && (button == 0 || button == 1) &&
        viewIndex >= 0 && viewIndex < static_cast<int>(slots_.size()) &&
        slots_[viewIndex].slotIndex >= 0) {
        dragActive_ = true;
        dragButton_ = button;
        dragSlots_.clear();
        return true;
    }
    performClick(viewIndex, button);
    return true;
}

bool AbstractInventoryScreen::mouseMoved(double mouseX, double mouseY) {
    hoveredViewIndex_ = slotAt(mouseX, mouseY);
    // Java HandledScreen.mouseDragged: while a quick-craft drag is armed,
    // every slot the cursor passes over that can accept the carried stack
    // joins the distribution set (deduped, like Java's quickCraftSlots).
    // The count check mirrors ScreenHandler: the cursor must hold more
    // items than slots already collected so every slot gets at least one.
    if (dragActive_ && hoveredViewIndex_ >= 0 &&
        hoveredViewIndex_ < static_cast<int>(slots_.size())) {
        const int slotIndex = slots_[hoveredViewIndex_].slotIndex;
        if (slotIndex >= 0 && canDragAcceptSlot(slotIndex) &&
            cursorStack_.count > static_cast<int>(dragSlots_.size()) &&
            std::find(dragSlots_.begin(), dragSlots_.end(), slotIndex) ==
                dragSlots_.end()) {
            dragSlots_.push_back(slotIndex);
        }
    }
    return Screen::mouseMoved(mouseX, mouseY);
}

void AbstractInventoryScreen::distributeDrag(const std::vector<int>& slotIndices,
                                             int mode) {
    // Java ScreenHandler QUICK_CRAFT stage 2: mode 0 splits the carried
    // stack evenly (floor share per slot, capped by slot max), mode 1
    // places a single item per slot. Slots already holding the same item
    // are topped up; the unplaceable remainder stays on the cursor.
    const int count = static_cast<int>(slotIndices.size());
    const inventory::ItemStack carried = cursorStack_;
    int remaining = carried.count;
    for (const int slotIndex : slotIndices) {
        const inventory::ItemStack current = getSlotStack(slotIndex);
        if (!current.isEmpty() && !stacksEquivalent(current, carried))
            continue;
        const int existing = current.isEmpty() ? 0 : current.count;
        const int share = mode == 0 ? carried.count / count : 1;
        const int placed =
            std::min(share + existing, carried.getMaxCount());
        remaining -= placed - existing;
        inventory::ItemStack next = current.isEmpty() ? carried : current;
        next.count = placed;
        setSlotStack(slotIndex, next);
        syncSlot(slotIndex);
    }
    inventory::ItemStack leftover = carried;
    leftover.count = remaining;
    cursorStack_ = remaining > 0 ? leftover : inventory::ItemStack();
}

bool AbstractInventoryScreen::mouseReleased(double mouseX, double mouseY, int button) {
    if (dragActive_) {
        if (button != dragButton_) {
            // Java cancels the drag when a different button is released.
            dragActive_ = false;
            dragSlots_.clear();
            return true;
        }
        dragActive_ = false;
        const int mode = dragButton_;
        const std::vector<int> dragged = std::move(dragSlots_);
        dragSlots_.clear();
        dragButton_ = -1;
        if (dragged.empty()) {
            // Press+release on a slot without dragging over others
            // resolves as a normal click at the release position —
            // Java always sends PICKUP here (Shift is ignored while
            // the cursor holds a stack).
            const int viewIndex = slotAt(mouseX, mouseY);
            hoveredViewIndex_ = viewIndex;
            if (viewIndex < 0) {
                if (!cursorStack_.isEmpty() && !onSlotClick_ && onDropStack_ &&
                    (button == 0 || button == 1)) {
                    dropFromCursor(button == 0 ? cursorStack_.count : 1);
                }
            } else {
                performClick(viewIndex, button, true);
            }
            return true;
        }
        if (onSlotClick_) {
            // Java protocol: a real QUICK_CRAFT transaction — START,
            // ADD_SLOT per dragged slot, END. The server distributes
            // and resyncs; the client does not predict.
            const int heldButtonType = mode;
            const auto pack = [heldButtonType](int stage) {
                return (stage & 3) | ((heldButtonType & 3) << 2);
            };
            onSlotClick_(-999, pack(0), 5, cursorStack_);
            for (const int slotIndex : dragged)
                onSlotClick_(slotIndex, pack(1), 5, cursorStack_);
            onSlotClick_(-999, pack(2), 5, cursorStack_);
        } else {
            distributeDrag(dragged, mode);
        }
        return true;
    }
    return Screen::mouseReleased(mouseX, mouseY, button);
}

bool AbstractInventoryScreen::mouseScrolled(double amount) {
    if (visibleGridRows() <= 0) return false;
    scrollOffset_ = std::clamp(scrollOffset_ + (amount > 0 ? -1 : 1), 0, 64);
    slots_ = buildSlots();
    return true;
}

void AbstractInventoryScreen::requestClose() {
    // Java ContainerScreen.removed -> Container.close: a stack still held on
    // the cursor is dropped as an item entity instead of being lost.
    if (!cursorStack_.isEmpty() && onDropStack_) {
        onDropStack_(cursorStack_);
        cursorStack_ = inventory::ItemStack();
    }
    if (onClose_) onClose_();
}

bool AbstractInventoryScreen::keyPressed(int key) {
    if (key == GLFW_KEY_E || key == GLFW_KEY_ESCAPE) {
        requestClose();
        return true;
    }
    // Number keys swap the hovered slot with a hotbar slot (Java SWAP).
    // Java's handleHotbarKeyPressed ignores the keys while the cursor
    // holds a stack or no slot is focused.
    if (cursorStack_.isEmpty() && hoveredViewIndex_ >= 0 &&
        hoveredViewIndex_ < static_cast<int>(slots_.size()) &&
        key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        const int idx = key - GLFW_KEY_1;
        const int wIdx = hotbarWindowIndex(idx);
        const int hoveredSlot = slots_[hoveredViewIndex_].slotIndex;
        if (hoveredSlot < 0) {
            // Creative source slot: the grid holds infinite templates, so a
            // number key overwrites the hotbar slot with the hovered item —
            // whatever was there is deleted. Only the private protocol can
            // do this locally; on the Java protocol the server owns slots.
            if (!onSlotClick_) {
                inventory::ItemStack give =
                    stackForSlot(slots_[hoveredViewIndex_]);
                if (give.count > give.getMaxCount())
                    give.count = give.getMaxCount();
                if (give.count <= 0) give.count = 1;
                setSlotStack(wIdx, give);
                syncSlot(wIdx);
            }
            return true;
        }
        if (onSlotClick_) {
            // Server-authoritative: Java sends ClickWindow SWAP with the
            // hotbar index as `button` and the hovered slot as `slot`.
            onSlotClick_(slots_[hoveredViewIndex_].slotIndex, idx, 2, cursorStack_);
            return true;
        }
        // Java SWAP exchanges the focused slot's stack with the hotbar slot;
        // the cursor is empty here so it stays untouched.
        const inventory::ItemStack hoveredStack = getSlotStack(hoveredSlot);
        const inventory::ItemStack hotbarStack = getSlotStack(wIdx);
        setSlotStack(wIdx, hoveredStack);
        setSlotStack(hoveredSlot, hotbarStack);
        syncSlot(wIdx);
        syncSlot(hoveredSlot);
        return true;
    }
    // Q drops the hovered stack (Java THROW): plain Q drops one, Ctrl+Q all.
    // Java's server ignores THROW while the cursor holds a stack, and the
    // local prediction below would desync — skip the key entirely then.
    if (key == GLFW_KEY_Q && cursorStack_.isEmpty() && hoveredViewIndex_ >= 0 &&
        hoveredViewIndex_ < static_cast<int>(slots_.size()) &&
        slots_[hoveredViewIndex_].slotIndex >= 0) {
        const int windowSlot = slots_[hoveredViewIndex_].slotIndex;
        const bool dropAll = Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_CONTROL) ||
                             Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_CONTROL);
        if (onSlotClick_) {
            onSlotClick_(windowSlot, dropAll ? 1 : 0, 4, cursorStack_);
            return true;
        }
        inventory::ItemStack stack = getSlotStack(windowSlot);
        if (!stack.isEmpty()) {
            const int dropped = dropAll ? stack.count : 1;
            if (onDropStack_) {
                onDropStack_(inventory::itemStackWithCount(stack, dropped));
            }
            stack.count -= dropped;
            if (stack.count <= 0) stack = inventory::ItemStack();
            setSlotStack(windowSlot, stack);
            syncSlot(windowSlot);
        }
        return true;
    }
    return Screen::keyPressed(key);
}

void AbstractInventoryScreen::drawItemIcon(const DrawContext& context, const inventory::ItemStack& stack,
                                           int x, int y, int size) {
    if (stack.isEmpty()) return;
    // filled_map renders its live map texture (Java MapRenderer), not the
    // item's flat sprite.
    if (stack.mapId >= 0) {
        if (const auto* def = inventory::ItemRegistry::byId(stack.item);
            def && def->identifier == "minecraft:filled_map") {
            const std::string path = Client::mapIconPath(stack.mapId);
            if (!path.empty() && context.image) {
                context.image(path, x, y, size, size,
                              0, 0, 128, 128, 128, 128, 0xffffffffu);
                return;
            }
        }
    }
    const inventory::ItemIcon icon = inventory::iconForItem(stack.item);
    if (icon.blockCube && context.blockModel && !icon.blockModelName.empty()) {
        context.blockModel(icon.blockModelName, x, y, size);
    } else if (icon.blockCube && context.blockItem) {
        context.blockItem(icon.block.top, icon.block.xSide, icon.block.zSide, x, y, size);
    } else if (!icon.sprite.empty() && context.image) {
        // Java PotionItem's builtin renderer draws the bottle sprite then
        // the potion_overlay sprite tinted with PotionUtil.getColor(stack).
        const auto* pdef = inventory::ItemRegistry::byId(stack.item);
        const std::string pid = pdef ? pdef->identifier : std::string();
        if (pid == "minecraft:potion" || pid == "minecraft:splash_potion" ||
            pid == "minecraft:lingering_potion") {
            const char* bottle =
                pid == "minecraft:splash_potion" ? "minecraft/textures/item/splash_potion.png"
                : pid == "minecraft:lingering_potion" ? "minecraft/textures/item/lingering_potion.png"
                                                     : "minecraft/textures/item/potion.png";
            context.image(bottle, x, y, size, size,
                          0, 0, 16, 16, 16, 16, 0xffffffffu);
            const unsigned int tint = 0xff000000u | item::potionColor(stack);
            context.image("minecraft/textures/item/potion_overlay.png",
                          x, y, size, size,
                          0, 0, 16, 16, 16, 16, tint);
        } else {
            context.image(icon.sprite, x, y, size, size,
                          0, 0, 16, 16, 16, 16, 0xffffffffu);
        }
    } else if (context.builtinItem) {
        // Java BuiltinModelItemRenderer: builtin/entity items (shield)
        // draw their entity model cuboids, not a sprite.
        context.builtinItem(stack.item, x, y, size);
    }
    // Java ItemStack.hasGlint: enchanted items get the scrolling
    // enchanted_item_glint overlay.
    if (stackHasGlint(stack)) drawItemGlint(context, x, y, size);
    // Java ItemRenderer.renderGuiItem cooldown overlay: translucent white
    // fill covering the bottom `progress` fraction of the item.
    const float cd = client::ItemCooldowns::progress(stack.item);
    if (cd > 0.0f && context.fill) {
        const int top = y + static_cast<int>(std::floor(size * (1.0f - cd)));
        const int h = static_cast<int>(std::ceil(size * cd));
        if (h > 0) context.fill(x, top, size, h, 0x7fffffffU);
    }
    drawItemDurabilityBar(context, stack, x, y, size);
}

// Java MathHelper.hsvToRgb(hue, saturation, value) -> 0xRRGGBB.
static unsigned int hsvToRgb(float hue, float saturation, float value) {
    int i = static_cast<int>(hue * 6.0f) % 6;
    const float f = hue * 6.0f - static_cast<float>(i);
    const float p = value * (1.0f - saturation);
    const float q = value * (1.0f - f * saturation);
    const float t = value * (1.0f - (1.0f - f) * saturation);
    float r, g, b;
    switch (i) {
        case 0: r = value; g = t;     b = p; break;
        case 1: r = q;     g = value; b = p; break;
        case 2: r = p;     g = value; b = t; break;
        case 3: r = p;     g = q;     b = value; break;
        case 4: r = t;     g = p;     b = value; break;
        default: r = value; g = p;    b = q; break;
    }
    const auto ch = [](float v) {
        return static_cast<unsigned int>(
            std::clamp(static_cast<int>(v * 255.0f + 0.5f), 0, 255));
    };
    return (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

void AbstractInventoryScreen::drawItemDurabilityBar(
    const DrawContext& context, const inventory::ItemStack& stack,
    int x, int y, int size) {
    // Java ItemRenderer.renderGuiItemOverlay damaged branch: black 13x2
    // strip at the item's bottom edge with a 1px color fill whose width
    // and hue track remaining durability. Icon space is 16x16; scale to
    // whatever pixel size the caller uses.
    if (!context.fill || stack.isEmpty() || stack.damage <= 0) return;
    const int maxDamage = inventory::itemMaxDamage(stack.item);
    if (maxDamage <= 0) return;
    const float remaining =
        std::max(0.0f, static_cast<float>(maxDamage - stack.damage) /
                          static_cast<float>(maxDamage));
    const float s = static_cast<float>(size) / 16.0f;
    const int bx = x + static_cast<int>(std::lround(2.0f * s));
    const int by = y + static_cast<int>(std::lround(13.0f * s));
    const int bw = static_cast<int>(std::lround(13.0f * s));
    const int bh = std::max(1, static_cast<int>(std::lround(2.0f * s)));
    context.fill(bx, by, bw, bh, 0xFF000000u);
    const int fw = static_cast<int>(
        std::lround(13.0f * s * remaining));
    const int fh = std::max(1, static_cast<int>(std::lround(s)));
    if (fw <= 0) return;
    const unsigned int color = hsvToRgb(remaining / 3.0f, 1.0f, 1.0f);
    context.fill(bx, by, fw, fh, 0xFF000000u | color);
}

bool AbstractInventoryScreen::stackHasGlint(const inventory::ItemStack& stack) {
    return !stack.enchantments.empty() || !stack.storedEnchantments.empty();
}

void AbstractInventoryScreen::drawItemGlint(const DrawContext& context,
                                            int x, int y, int size) {
    // Preferred path: Renderer::drawGlint, a faithful port of Java's
    // ItemRenderer.renderGlint (rotated texture matrix, additive blend).
    if (context.glint) {
        context.glint(x, y, size, size);
        return;
    }
    // Fallback for contexts without GL glint support: 4x4 scrolling tiles.
    if (!context.image) return;
    const double t = glfwGetTime();
    constexpr int kTiles = 4;
    const int tw = (size + kTiles - 1) / kTiles;
    const int th = (size + kTiles - 1) / kTiles;
    for (int ty = 0; ty < kTiles; ++ty) {
        for (int tx = 0; tx < kTiles; ++tx) {
            const int dx = x + tx * tw;
            const int dy = y + ty * th;
            const int dw = std::min(tw, x + size - dx);
            const int dh = std::min(th, y + size - dy);
            if (dw <= 0 || dh <= 0) continue;
            const int u = static_cast<int>(
                std::fmod(t * 22.0 + tx * 19.0, 48.0));
            const int v = static_cast<int>(
                std::fmod(t * 15.0 + ty * 23.0, 48.0));
            context.image("minecraft/textures/misc/enchanted_item_glint_alpha.png",
                          dx, dy, dw, dh, u, v, 16, 16, 64, 64,
                          0xffffffffu);
        }
    }
}

std::vector<std::pair<std::string, unsigned int>>
AbstractInventoryScreen::tooltipLinesFor(const inventory::ItemStack& stack,
                                         bool includeCount,
                                         const client::item::TooltipContext* context) {
    // Java PotionItem.getName: potion-family items translate through
    // "item.minecraft.<kind>.effect.<base>" using the Potion registry's
    // baseName (long_/strong_ variants share the base potion's name).
    std::string potionName;
    const auto* stackDef = inventory::ItemRegistry::byId(stack.item);
    const std::string stackId = stackDef ? stackDef->identifier : std::string();
    const bool isPotionItem =
        stackId == "minecraft:potion" ||
        stackId == "minecraft:splash_potion" ||
        stackId == "minecraft:lingering_potion";
    if (isPotionItem && stack.customName.empty()) {
        const item::Potion* potion = item::potionForStack(stack);
        const std::string kind =
            stackId == "minecraft:splash_potion" ? "splash_potion"
            : stackId == "minecraft:lingering_potion" ? "lingering_potion"
                                                     : "potion";
        const std::string& base = potion->baseName().empty()
            ? potion->name().substr(potion->name().find(':') + 1)
            : potion->baseName();
        const std::string key = "item.minecraft." + kind + ".effect." + base;
        if (Texts::I18n::hasTranslation(key))
            potionName = Texts::I18n::translate(key);
    }
    const std::string baseName = !stack.customName.empty()
        ? stack.customName
        : !potionName.empty() ? potionName : itemName(stack.item);
    const std::string label = baseName +
        (includeCount && stack.count > 1
             ? " x" + std::to_string(stack.count) : "");
    // Java ItemStack.getTooltip: enchantment names render under the item
    // name (stored enchants on books too). Enchantment.getName colors the
    // whole line GRAY, or RED for curses; the roman level suffix is
    // appended unless level == 1 && maxLevel == 1.
    std::vector<std::pair<std::string, unsigned int>> lines;
    lines.emplace_back(label, 0xFFFFFFFFu);
    // Java PotionUtil.buildTooltip: effect names + "When Applied:"
    // attribute section for potion-family items.
    if (isPotionItem)
        item::appendPotionTooltipLines(stack, lines);
    auto addEnchants = [&](const std::vector<enchantment::Slot>& slots) {
        for (const auto& slot : slots) {
            if (slot.id < 0 || slot.id >= enchantment::COUNT) continue;
            lines.emplace_back(enchantment::displayName(slot.id, slot.level),
                               enchantment::def(slot.id).cursed
                                   ? 0xFFFF5555u : 0xFFAAAAAAu);
        }
    };
    addEnchants(stack.enchantments);
    addEnchants(stack.storedEnchantments);
    // Java WrittenBookItem.appendTooltip: "by <author>" and the
    // generation label in gray under the title.
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    if (def && def->identifier == "minecraft:written_book") {
        if (!stack.bookAuthor.empty())
            lines.emplace_back("by " + stack.bookAuthor, 0xFFAAAAAAu);
        static const char* const kGenerations[] = {
            "Original", "Copy of Original", "Copy of a Copy",
            "Copy of a Copy of a Copy"};
        const int gen = std::clamp(stack.bookGeneration, 0, 3);
        lines.emplace_back(kGenerations[gen], 0xFFAAAAAAu);
    }
    // Java ItemStack.getTooltip attribute section: blank line, gray
    // "When in main hand:" header, then dark-green " = total" lines for
    // attack damage (base 1.0 + item modifier + sharpness vs default) and
    // attack speed (base 4.0 + modifier).
    if (inventory::hasAttackAttributes(stack.item)) {
        const auto attrs = inventory::combatAttributesForItem(stack.item);
        auto fmt = [](float v) {
            char buf[32];
            if (std::fabs(v - std::round(v)) < 0.005f)
                std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round(v)));
            else
                std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(v));
            std::string s = buf;
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
            return s;
        };
        const float dmg = attrs.attackDamage +
            enchantment::attackDamageBonus(
                stack, enchantment::MobGroup::kDefault);
        lines.emplace_back("", 0xFFFFFFFFu);
        lines.emplace_back(
            Texts::I18n::hasTranslation("item.modifiers.mainhand")
                ? Texts::I18n::translate("item.modifiers.mainhand")
                : "When in main hand:",
            0xFFAAAAAAu);
        lines.emplace_back(
            Texts::I18n::translate("attribute.modifier.equals.0",
                {fmt(dmg), Texts::I18n::hasTranslation(
                     "attribute.name.generic.attackDamage")
                     ? Texts::I18n::translate(
                           "attribute.name.generic.attackDamage")
                     : "Attack Damage"}),
            0xFF00AA00u);
        lines.emplace_back(
            Texts::I18n::translate("attribute.modifier.equals.0",
                {fmt(attrs.attackSpeed), Texts::I18n::hasTranslation(
                     "attribute.name.generic.attackSpeed")
                     ? Texts::I18n::translate(
                           "attribute.name.generic.attackSpeed")
                     : "Attack Speed"}),
            0xFF00AA00u);
    }
    // Java ItemStack.getTooltip advanced section (context.isAdvanced()):
    // durability line, the registry id in dark gray, and the NBT tag count.
    if (context && context->isAdvanced()) {
        const int maxDamage = inventory::itemMaxDamage(stack.item);
        if (maxDamage > 0 && stack.damage > 0) {
            lines.emplace_back(
                Texts::I18n::translate("item.durability",
                    {std::to_string(maxDamage - stack.damage),
                     std::to_string(maxDamage)}),
                0xFFFFFFFFu);
        }
        if (stackDef)
            lines.emplace_back(stackDef->identifier, 0xFF555555u);
        // Java counts the root NBT compound's keys; our ItemStack extras
        // (name/enchants/book/potion/firework) are the serialized tag, so
        // count the populated groups as the approximation.
        int tagCount = 0;
        if (!stack.customName.empty()) ++tagCount;
        if (!stack.enchantments.empty()) ++tagCount;
        if (!stack.storedEnchantments.empty()) ++tagCount;
        if (!stack.bookPages.empty() || !stack.bookTitle.empty() ||
            !stack.bookAuthor.empty()) ++tagCount;
        if (!stack.potionType.empty() || stack.customPotionColor >= 0 ||
            !stack.customPotionEffects.empty()) ++tagCount;
        if (!stack.fireworkExplosions.empty() || stack.fireworkFlight != 0) ++tagCount;
        if (stack.mapId >= 0) ++tagCount;
        if (stack.damage > 0) ++tagCount;
        if (tagCount > 0) {
            lines.emplace_back(
                Texts::I18n::translate("item.nbt_tags",
                    {std::to_string(tagCount)}),
                0xFF555555u);
        }
    }
    return lines;
}

std::string AbstractInventoryScreen::itemName(int itemId) {
    return inventory::ItemRegistry::displayNameForId(itemId);
}

void AbstractInventoryScreen::drawPlayerModel(const DrawContext& context,
                                              double mouseX, double mouseY) const {
    // Like Java's InventoryScreen.drawEntity: render the real 3D player model
    // into the preview area, yawed slightly by the mouse position.
    if (!context.playerModel) return;
    // Preview rect in container space (matches Java's x+51, y+75, size 30).
    const int rx = 38 + playerModelXOffset();
    const int ry = 30 + playerModelYOffset();
    const int rw = playerModelWidth();
    const int rh = playerModelHeight();
    const int px = panelX_ + rx * scale_;
    const int py = panelY_ + ry * scale_;
    const int pw = rw * scale_;
    const int ph = rh * scale_;
    // Model faces the camera (yaw ~180) and drags with the mouse like Java.
    const float yaw = 180.0f + static_cast<float>(mouseX - (px + pw * 0.5)) * 0.35f;
    context.playerModel(px, py, pw, ph, yaw);
}

void AbstractInventoryScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    const int screenW = width_;
    const int screenH = height_;
    const int panelWPx = panelW_ * scale_;
    const int panelHPx = panelHeight() * scale_;

    if (context.fill) {
        context.fill(0, 0, screenW, screenH, 0xC0101010u);
        // Base panel color shows through any gaps in the background texture.
        context.fill(panelX_, panelY_, panelWPx, panelHPx, 0xFFC6C6C6u);
    }
    drawBackground(context);
    if (hasPlayerModel()) drawPlayerModel(context, mouseX, mouseY);
    if (context.text) {
        // Like Java's drawForeground: title near the top of the panel.
        context.text(title_, panelX_ + 97 * scale_, panelY_ + 8 * scale_,
                     0xFF404040u, false, std::max(1, scale_ - 1));
    }

    const int pitch = SLOT_PITCH * scale_;
    const int iconSize = 14 * scale_;
    const int iconPad = (pitch - iconSize) / 2;
    const int hovered = slotAt(mouseX, mouseY);
    inventory::ItemStack hoveredStack;

    for (int i = 0; i < static_cast<int>(slots_.size()); ++i) {
        const SlotRect& slot = slots_[i];
        const int sx = panelX_ + slot.x * scale_;
        const int sy = panelY_ + slot.y * scale_;
        if (i == hovered && context.fill) {
            context.fill(sx, sy, pitch, pitch, 0x40FFFFFFu);
        }
        const inventory::ItemStack stack = stackForSlot(slot);
        if (!stack.isEmpty()) {
            drawItemIcon(context, stack, sx + iconPad, sy + iconPad, iconSize);
            if (stack.count > 1 && context.text) {
                // Bigger count readout: scale-2 glyphs (16px), bottom-right
                // of the slot like Java's item-count overlay. Java draws
                // drawStringWithShadow — dark offset copy under the bright
                // text so it stays readable on light icons.
                constexpr int countScale = 2;
                const std::string countText = std::to_string(stack.count);
                const int countW = context.textWidth
                    ? context.textWidth(countText, countScale)
                    : static_cast<int>(countText.size()) * 6 * countScale;
                const int countX = sx + pitch - countW - 2;
                const int countY = sy + pitch - 8 * countScale - 2;
                context.text(countText, countX + countScale, countY + countScale,
                             0xFF3F3F3Fu, false, countScale);
                context.text(countText, countX, countY,
                             0xFFFFFFFFu, false, countScale);
            }
        }
        if (i == hovered) hoveredStack = stack;
    }

    // Cursor stack follows the mouse.
    if (!cursorStack_.isEmpty()) {
        drawItemIcon(context, cursorStack_, static_cast<int>(mouseX) - iconSize / 2,
                     static_cast<int>(mouseY) - iconSize / 2, iconSize);
        if (cursorStack_.count > 1 && context.text) {
            constexpr int countScale = 2;
            const std::string countText = std::to_string(cursorStack_.count);
            const int countW = context.textWidth
                ? context.textWidth(countText, countScale)
                : static_cast<int>(countText.size()) * 6 * countScale;
            context.text(countText,
                         static_cast<int>(mouseX) + iconSize / 2 - countW - 2,
                         static_cast<int>(mouseY) + iconSize / 2 - 8 * countScale - 2,
                         0xFFFFFFFFu, false, countScale);
        }
    }

    // Hover tooltip.
    if (hovered >= 0 && !hoveredStack.isEmpty() && context.fill && context.text) {
        constexpr int tooltipScale = 2;
        const auto lines = tooltipLinesFor(hoveredStack, true, tooltipContext_);
        int maxW = 0;
        for (const auto& line : lines)
            maxW = std::max(maxW, context.textWidth
                ? context.textWidth(line.first, tooltipScale)
                : static_cast<int>(line.first.size()) * 6 * tooltipScale);
        const int tx = static_cast<int>(mouseX) + 16;
        const int ty = static_cast<int>(mouseY) - 10;
        const int lineH = 12;
        const int boxH = static_cast<int>(lines.size()) * lineH + 6;
        context.fill(tx - 3, ty - 3, maxW + 6, boxH, 0xFF000000u);
        int ly = ty;
        for (const auto& line : lines) {
            context.text(line.first, tx, ly, line.second, false,
                         tooltipScale);
            ly += lineH;
        }
    }
}

} // namespace Client::Gui::Screens::InGame
