#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "client/MapTextureCache.h"
#include "inventory/ItemRegistry.h"
#include "item/Item.h"
#include "render/Window.h"

#include <algorithm>
#include <cmath>
#include <GLFW/glfw3.h>

namespace Client::Gui::Screens::InGame {

namespace {

constexpr int SLOT_PITCH = 18; // container pixels, like Minecraft's 18px slots

// Java ArmorItem.getSlotType: which armor slot (0-3) an item equips into.
int armorSlotForItem(int itemId) {
    if (const item::Item* itemObj = inventory::ItemRegistry::itemForId(itemId)) {
        return itemObj->getArmorSlot();
    }
    return -1;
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
                cur.item == stack.item && cur.damage == stack.damage &&
                cur.customName == stack.customName &&
                cur.count < maxStack;
            const bool empty = pass == 1 && cur.isEmpty();
            if (!merge && !empty) continue;
            const int room = merge ? maxStack - cur.count : maxStack;
            const int moved = std::min(room, stack.count);
            inventory::ItemStack next = merge ? cur
                : inventory::ItemStack(stack.item, 0, stack.damage);
            next.count += moved;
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
        const int amount = button == 1 ? 1 : 64;
        const inventory::ItemStack give(slot.itemId, amount);
        if (cursorStack_.isEmpty()) {
            cursorStack_ = give;
        } else if (cursorStack_.item == give.item && cursorStack_.count < 64) {
            cursorStack_.count = 64;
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
        armorSlotForItem(cursorStack_.item) != armorIdx) {
        return;
    }

    if (!rightClick) {
        // Java: clicking an armor item in the inventory equips it, swapping
        // with whatever is already worn in that slot.
        if (autoEquipOnClick() && cursorStack_.isEmpty() && !current.isEmpty() && !isArmorSlot) {
            const int equipSlot = armorSlotForItem(current.item);
            if (equipSlot >= 0) {
                const int armorIndex =
                    inventory::PlayerInventory::ARMOR_BASE + equipSlot;
                const inventory::ItemStack worn =
                    getSlotStack(armorIndex);
                setSlotStack(armorIndex, current);
                setSlotStack(idx, worn);
                syncSlot(idx);
                syncSlot(armorIndex);
                return;
            }
        }
        if (cursorStack_.isEmpty()) {
            if (!current.isEmpty()) {
                cursorStack_ = current;
                setSlotStack(idx, inventory::ItemStack());
                syncSlot(idx);
            }
        } else if (current.isEmpty() || (current.item == cursorStack_.item &&
                   current.customName == cursorStack_.customName && current.count < 64)) {
            const int moved = current.isEmpty()
                ? std::min(cursorStack_.count, 64)
                : std::min(64 - current.count, cursorStack_.count);
            inventory::ItemStack next = current.isEmpty()
                ? inventory::ItemStack(cursorStack_.item, moved, cursorStack_.damage)
                : current;
            if (!current.isEmpty()) next.count += moved;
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
            cursorStack_ = inventory::ItemStack(current.item, taken, current.damage);
            inventory::ItemStack next = current;
            next.count -= taken;
            setSlotStack(idx, next);
            syncSlot(idx);
        }
    } else if (current.isEmpty() || (current.item == cursorStack_.item &&
               current.customName == cursorStack_.customName && current.count < 64)) {
        inventory::ItemStack next = current.isEmpty() ? inventory::ItemStack(cursorStack_.item, 0, cursorStack_.damage) : current;
        next.count += 1;
        cursorStack_.count -= 1;
        if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
        setSlotStack(idx, next);
        syncSlot(idx);
    }
}

bool AbstractInventoryScreen::mouseClicked(double mouseX, double mouseY, int button) {
    const int viewIndex = slotAt(mouseX, mouseY);
    hoveredViewIndex_ = viewIndex;
    // Java ScreenHandler.onSlotClick mapping: middle-click clones (creative),
    // shift-click quick-moves, everything else is a pickup.
    int actionType = 0; // PICKUP
    int clickButton = button;
    if (button == 2) {
        actionType = 3; // CLONE
        clickButton = 0;
    } else if (Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT) ||
               Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_SHIFT)) {
        actionType = 1; // QUICK_MOVE
        clickButton = 0;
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
    if (onSlotClick_ && viewIndex >= 0 && viewIndex < static_cast<int>(slots_.size()) &&
        slots_[viewIndex].slotIndex >= 0) {
        // Java ClickWindowC2SPacket carries the CURSOR stack after the click.
        onSlotClick_(slots_[viewIndex].slotIndex, clickButton, actionType, cursorStack_);
    }
    return true;
}

bool AbstractInventoryScreen::mouseMoved(double mouseX, double mouseY) {
    hoveredViewIndex_ = slotAt(mouseX, mouseY);
    return Screen::mouseMoved(mouseX, mouseY);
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
        slots_[hoveredViewIndex_].slotIndex >= 0 &&
        key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        const int idx = key - GLFW_KEY_1;
        const int wIdx = hotbarWindowIndex(idx);
        if (onSlotClick_) {
            // Server-authoritative: Java sends ClickWindow SWAP with the
            // hotbar index as `button` and the hovered slot as `slot`.
            onSlotClick_(slots_[hoveredViewIndex_].slotIndex, idx, 2, cursorStack_);
            return true;
        }
        // Java SWAP exchanges the focused slot's stack with the hotbar slot;
        // the cursor is empty here so it stays untouched.
        const int hoveredSlot = slots_[hoveredViewIndex_].slotIndex;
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
                onDropStack_(inventory::ItemStack(stack.item, dropped, stack.damage));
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
    if (icon.blockCube && context.blockItem) {
        context.blockItem(icon.block.top, icon.block.xSide, icon.block.zSide, x, y, size);
    } else if (!icon.sprite.empty() && context.image) {
        context.image(icon.sprite, x, y, size, size,
                      0, 0, 16, 16, 16, 16, 0xffffffffu);
    }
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
                // of the slot like Java's item-count overlay.
                constexpr int countScale = 2;
                const std::string countText = std::to_string(stack.count);
                const int countW = context.textWidth
                    ? context.textWidth(countText, countScale)
                    : static_cast<int>(countText.size()) * 6 * countScale;
                context.text(countText, sx + pitch - countW - 2,
                             sy + pitch - 8 * countScale - 2,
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
        const std::string baseName = !hoveredStack.customName.empty()
            ? hoveredStack.customName
            : itemName(hoveredStack.item);
        const std::string label = baseName +
            (hoveredStack.count > 1 ? " x" + std::to_string(hoveredStack.count) : "");
        const int tw = context.textWidth ? context.textWidth(label, tooltipScale)
                                         : static_cast<int>(label.size()) * 6 * tooltipScale;
        const int tx = static_cast<int>(mouseX) + 16;
        const int ty = static_cast<int>(mouseY) - 10;
        context.fill(tx - 3, ty - 3, tw + 6, 22, 0xFF000000u);
        context.text(label, tx, ty, 0xFFFFFFFFu, false, tooltipScale);
    }
}

} // namespace Client::Gui::Screens::InGame
