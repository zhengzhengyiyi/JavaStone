#include "client/gui/screen/ingame/EnchantScreen.h"

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"
#include "render/Window.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr const char* kBackground =
    "minecraft/textures/gui/container/enchanting_table.png";

int textWidth(const DrawContext& context, const std::string& text,
              int scale) {
    return context.textWidth ? context.textWidth(text, scale) :
           static_cast<int>(text.size()) * 6 * scale;
}
} // namespace

EnchantScreen::EnchantScreen(
    std::string title,
    std::shared_ptr<inventory::PlayerInventory> inventory,
    EnchantSlotCallback onEnchantSlot, EnchantCallback onEnchant,
    InvSlotCallback onInvSlot, DropStackCallback onDropStack,
    std::function<void()> onClose)
    : Client::Gui::Screen(std::move(title)),
      inventory_(std::move(inventory)),
      onEnchantSlot_(std::move(onEnchantSlot)),
      onEnchant_(std::move(onEnchant)),
      onInvSlot_(std::move(onInvSlot)),
      onDropStack_(std::move(onDropStack)),
      onClose_(std::move(onClose)) {}

void EnchantScreen::init(int width, int height) {
    Client::Gui::Screen::init(width, height);
    (void)width; (void)height;
}

void EnchantScreen::setState(
    const network::packet::s2c::play::OpenEnchantingTableS2CPacket& packet) {
    enchantItem_ = packet.item;
    enchantLapis_ = packet.lapis;
    for (int i = 0; i < 3; ++i) offers_[i] = packet.offers[i];
    xpLevel_ = packet.playerXpLevel;
}

bool EnchantScreen::offerEnabled(int i) const {
    // Java EnchantingScreen: power>0, lapis count >= i+1, and the
    // player's level covers both the button tier and the power cost.
    if (i < 0 || i > 2 || offers_[i].power <= 0 || enchantItem_.isEmpty())
        return false;
    int lapisCount = 0;
    if (!enchantLapis_.isEmpty()) {
        const auto* def = inventory::ItemRegistry::byId(enchantLapis_.item);
        if (def && def->identifier == "minecraft:lapis_lazuli")
            lapisCount = enchantLapis_.count;
    }
    const int tier = i + 1;
    return lapisCount >= tier && xpLevel_ >= tier &&
           xpLevel_ >= offers_[i].power;
}

int EnchantScreen::offerAt(double mouseX, double mouseY) const {
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    const double lx = (mouseX - panelX) / kScale;
    const double ly = (mouseY - panelY) / kScale;
    for (int i = 0; i < 3; ++i) {
        if (lx >= kOfferX && lx < kOfferX + kOfferW &&
            ly >= kOfferY + kOfferStep * i &&
            ly < kOfferY + kOfferStep * i + kOfferH)
            return i;
    }
    return -1;
}

int EnchantScreen::invSlotAt(double mouseX, double mouseY) const {
    if (!inventory_) return -1;
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    const int invX = panelX + kInvX * kScale;
    const int pitch = 18 * kScale;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 9; ++col) {
            const int sx = invX + col * pitch;
            const int sy = panelY + (kInvTopY + row * 18) * kScale;
            if (mouseX >= sx && mouseX < sx + pitch &&
                mouseY >= sy && mouseY < sy + pitch)
                return 9 + row * 9 + col;
        }
    }
    for (int i = 0; i < 9; ++i) {
        const int sx = invX + i * pitch;
        const int sy = panelY + kHotbarY * kScale;
        if (mouseX >= sx && mouseX < sx + pitch &&
            mouseY >= sy && mouseY < sy + pitch)
            return i;
    }
    return -1;
}

int EnchantScreen::slotAt(double mouseX, double mouseY, int* kind) const {
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    const int pitch = 18 * kScale;
    const int itemX = panelX + kItemSlotX * kScale;
    const int itemY = panelY + kItemSlotY * kScale;
    const int lapisX = panelX + kLapisSlotX * kScale;
    const int lapisY = panelY + kLapisSlotY * kScale;
    if (mouseX >= itemX && mouseX < itemX + pitch &&
        mouseY >= itemY && mouseY < itemY + pitch) {
        *kind = 0;
        return 0;
    }
    if (mouseX >= lapisX && mouseX < lapisX + pitch &&
        mouseY >= lapisY && mouseY < lapisY + pitch) {
        *kind = 1;
        return 1;
    }
    *kind = 2;
    return invSlotAt(mouseX, mouseY);
}

void EnchantScreen::syncEnchantSlot(int slot) {
    if (onEnchantSlot_) {
        const inventory::ItemStack& stack =
            slot == 0 ? enchantItem_ : enchantLapis_;
        onEnchantSlot_(slot, stack);
    }
}

void EnchantScreen::syncInvSlot(int slotIndex) {
    if (onInvSlot_ && slotIndex >= 0 && inventory_)
        onInvSlot_(slotIndex, inventory_->getSlotByIndex(slotIndex));
}

void EnchantScreen::activateEnchantSlot(int slot, int button) {
    inventory::ItemStack& target = slot == 0 ? enchantItem_ : enchantLapis_;
    const int maxCount = slot == 0 ? 1 : 64;
    const bool rightClick = button == 1;
    if (!rightClick) {
        if (cursorStack_.isEmpty()) {
            if (!target.isEmpty()) {
                cursorStack_ = target;
                target = inventory::ItemStack{};
                syncEnchantSlot(slot);
            }
        } else if (target.isEmpty() ||
                   (inventory::itemStackDataEqual(target, cursorStack_) &&
                    target.count < maxCount)) {
            const int moved = target.isEmpty()
                ? std::min(cursorStack_.count, maxCount)
                : std::min(maxCount - target.count, cursorStack_.count);
            if (target.isEmpty()) {
                target = inventory::itemStackWithCount(cursorStack_, moved);
            } else {
                target.count += moved;
            }
            cursorStack_.count -= moved;
            if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack{};
            syncEnchantSlot(slot);
        } else {
            inventory::ItemStack tmp = target;
            target = cursorStack_;
            if (target.count > maxCount) target.count = maxCount;
            cursorStack_ = tmp;
            syncEnchantSlot(slot);
        }
        return;
    }
    // Right click: pick up half the stack, or place a single item.
    if (cursorStack_.isEmpty()) {
        if (!target.isEmpty()) {
            const int taken = (target.count + 1) / 2;
            cursorStack_ = target;
            cursorStack_.count = taken;
            target.count -= taken;
            if (target.count <= 0) target = inventory::ItemStack{};
            syncEnchantSlot(slot);
        }
    } else if (target.isEmpty() ||
               (inventory::itemStackDataEqual(target, cursorStack_) &&
                target.count < maxCount)) {
        if (target.isEmpty()) {
            target = inventory::itemStackWithCount(cursorStack_, 1);
        } else {
            ++target.count;
        }
        --cursorStack_.count;
        if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack{};
        syncEnchantSlot(slot);
    }
}

void EnchantScreen::activateInvSlot(int slotIndex, int button) {
    if (!inventory_ || slotIndex < 0 ||
        slotIndex >= inventory::PlayerInventory::MAIN_SIZE) return;
    const inventory::ItemStack current =
        inventory_->getSlotByIndex(slotIndex);
    const bool rightClick = button == 1;
    if (!rightClick) {
        if (cursorStack_.isEmpty()) {
            if (!current.isEmpty()) {
                cursorStack_ = current;
                inventory_->setSlotByIndex(slotIndex, inventory::ItemStack());
                syncInvSlot(slotIndex);
            }
        } else if (current.isEmpty() ||
                   (inventory::itemStackDataEqual(current, cursorStack_) &&
                    current.count < current.getMaxCount())) {
            const int moved = current.isEmpty()
                ? std::min(cursorStack_.count, cursorStack_.getMaxCount())
                : std::min(current.getMaxCount() - current.count,
                           cursorStack_.count);
            inventory::ItemStack next = current.isEmpty()
                ? inventory::itemStackWithCount(cursorStack_, moved)
                : current;
            if (!current.isEmpty()) next.count += moved;
            cursorStack_.count -= moved;
            if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack{};
            inventory_->setSlotByIndex(slotIndex, next);
            syncInvSlot(slotIndex);
        } else {
            inventory_->setSlotByIndex(slotIndex, cursorStack_);
            cursorStack_ = current;
            syncInvSlot(slotIndex);
        }
        return;
    }
    if (cursorStack_.isEmpty()) {
        if (!current.isEmpty()) {
            const int taken = (current.count + 1) / 2;
            cursorStack_ = current;
            cursorStack_.count = taken;
            inventory::ItemStack rest = current;
            rest.count -= taken;
            if (rest.count <= 0) rest = inventory::ItemStack{};
            inventory_->setSlotByIndex(slotIndex, rest);
            syncInvSlot(slotIndex);
        }
    } else if (current.isEmpty() ||
               (inventory::itemStackDataEqual(current, cursorStack_) &&
                current.count < current.getMaxCount())) {
        if (current.isEmpty()) {
            inventory_->setSlotByIndex(
                slotIndex, inventory::itemStackWithCount(cursorStack_, 1));
        } else {
            inventory::ItemStack next = current;
            ++next.count;
            inventory_->setSlotByIndex(slotIndex, next);
        }
        --cursorStack_.count;
        if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack{};
        syncInvSlot(slotIndex);
    }
}

void EnchantScreen::dropHoveredStack(bool all) {
    int kind = -1;
    const int slot = slotAt(lastMouseX_, lastMouseY_, &kind);
    if (kind == 0 || kind == 1) {
        inventory::ItemStack& target = kind == 0 ? enchantItem_ : enchantLapis_;
        if (target.isEmpty() || !onDropStack_) return;
        const int n = all ? target.count : 1;
        inventory::ItemStack drop = target;
        drop.count = n;
        target.count -= n;
        if (target.count <= 0) target = inventory::ItemStack{};
        onDropStack_(drop);
        syncEnchantSlot(kind);
        return;
    }
    if (kind != 2 || slot < 0 || !inventory_ || !onDropStack_) return;
    inventory::ItemStack current = inventory_->getSlotByIndex(slot);
    if (current.isEmpty()) return;
    const int n = all ? current.count : 1;
    inventory::ItemStack drop = current;
    drop.count = n;
    current.count -= n;
    if (current.count <= 0) current = inventory::ItemStack{};
    inventory_->setSlotByIndex(slot, current);
    onDropStack_(drop);
    syncInvSlot(slot);
}

void EnchantScreen::drawCount(const DrawContext& context, const char* text,
                              int rightX, int bottomY) const {
    const int w = textWidth(context, text, kScale - 1);
    context.text(text, rightX - w, bottomY, 0xffffffffu, true, kScale - 1);
}

void EnchantScreen::render(const DrawContext& context, double mouseX,
                           double mouseY) {
    lastMouseX_ = mouseX;
    lastMouseY_ = mouseY;
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;

    if (context.fill)
        context.fill(0, 0, width_, height_, 0xC0101010u);
    if (context.image) {
        context.image(kBackground, panelX, panelY,
                      kPanelW * kScale, kPanelH * kScale,
                      0, 0, kPanelW, kPanelH, 256, 256, 0xffffffffu);
    }
    if (context.text) {
        context.text("Enchant", panelX + 12 * kScale,
                     panelY + 5 * kScale, 0xff404040u, false, kScale);
        context.text("Inventory", panelX + 8 * kScale,
                     panelY + 72 * kScale, 0xff404040u, false, kScale);
    }

    // Java's EnchantingScreen does draw the book model over the panel, but
    // per user preference the GUI stays clean — the animated book renders
    // on the enchanting table block in the world instead.

    // The two container slots with hover highlight.
    const int pitch = 18 * kScale;
    auto drawSlot = [&](int sx, int sy, const inventory::ItemStack& stack,
                        bool hovered) {
        if (context.fill && hovered)
            context.fill(sx, sy, pitch, pitch, 0x40ffffffu);
        if (!stack.isEmpty())
            AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                  pitch);
        if (stack.count > 1)
            drawCount(context, [&] {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%d", stack.count);
                return std::string(buf);
            }().c_str(), sx + pitch - 2 * kScale,
                      sy + pitch - 2 * kScale);
    };
    int kind = -1;
    slotAt(mouseX, mouseY, &kind);
    drawSlot(panelX + kItemSlotX * kScale, panelY + kItemSlotY * kScale,
             enchantItem_, kind == 0);
    drawSlot(panelX + kLapisSlotX * kScale, panelY + kLapisSlotY * kScale,
             enchantLapis_, kind == 1);

    // Three offer buttons (Java drawForeground): disabled row blits
    // (0,185), affordable (0,166)/(0,204 hovered), lapis icon at
    // (16*i,223) or (16*i,239) when unaffordable.
    for (int i = 0; i < 3; ++i) {
        const int bx = panelX + kOfferX * kScale;
        const int by = panelY + (kOfferY + kOfferStep * i) * kScale;
        const int bw = kOfferW * kScale;
        const int bh = kOfferH * kScale;
        const bool enabled = offerEnabled(i);
        const bool hovered = offerAt(mouseX, mouseY) == i;
        if (context.image) {
            int srcY = 185;
            if (enabled) srcY = hovered ? 204 : 166;
            context.image(kBackground, bx, by, bw, bh,
                          0, srcY, kOfferW, kOfferH, 256, 256,
                          0xffffffffu);
            if (offers_[i].power > 0) {
                const int iconY = enabled ? 223 : 239;
                context.image(kBackground, bx + kScale,
                              by + kScale, 16 * kScale, 16 * kScale,
                              16 * i, iconY, 16, 16, 256, 256,
                              0xffffffffu);
            }
        }
        if (context.text) {
            // Enchant clue + required level, right-aligned like Java's
            // enchantmentPower number at x~166.
            unsigned int color = enabled ? 0xff80ff20u : 0xffa0a0a0u;
            if (offers_[i].power > 0 && offers_[i].enchId >= 0) {
                const std::string name = enchantment::displayName(
                    offers_[i].enchId, offers_[i].enchLevel);
                const int nw = textWidth(context, name, kScale);
                context.text(name, bx + bw - nw - 4 * kScale,
                             by + 6 * kScale, color, false, kScale);
            }
            char lvl[16];
            std::snprintf(lvl, sizeof(lvl), "%d", offers_[i].power);
            const int lw = textWidth(context, lvl, kScale);
            context.text(lvl, bx + bw - lw - 2 * kScale,
                         by + (kOfferH - 8) * kScale, color, false,
                         kScale);
        }
    }

    // Player inventory grid + hotbar.
    const int invX = panelX + kInvX * kScale;
    const int pitchI = 18 * kScale;
    auto drawInvSlot = [&](int sx, int sy, int unified) {
        if (!inventory_) return;
        const inventory::ItemStack& stack =
            inventory_->getSlotByIndex(unified);
        const bool hovered = mouseX >= sx && mouseX < sx + pitchI &&
                             mouseY >= sy && mouseY < sy + pitchI;
        if (context.fill && hovered)
            context.fill(sx, sy, pitchI, pitchI, 0x40ffffffu);
        if (!stack.isEmpty()) {
            AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                  pitchI);
            if (stack.count > 1)
                drawCount(context,
                          ([&] {
                              char buf[16];
                              std::snprintf(buf, sizeof(buf), "%d",
                                            stack.count);
                              return std::string(buf);
                          })().c_str(),
                          sx + pitchI - 2 * kScale,
                          sy + pitchI - 2 * kScale);
        }
    };
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            drawInvSlot(invX + col * pitchI,
                        panelY + (kInvTopY + row * 18) * kScale,
                        9 + row * 9 + col);
    for (int i = 0; i < 9; ++i)
        drawInvSlot(invX + i * pitchI, panelY + kHotbarY * kScale, i);

    if (!cursorStack_.isEmpty()) {
        AbstractInventoryScreen::drawItemIcon(
            context, cursorStack_,
            static_cast<int>(mouseX) - pitch / 2,
            static_cast<int>(mouseY) - pitch / 2, pitch);
        if (cursorStack_.count > 1)
            drawCount(context,
                      ([&] {
                          char buf[16];
                          std::snprintf(buf, sizeof(buf), "%d",
                                        cursorStack_.count);
                          return std::string(buf);
                      })().c_str(),
                      static_cast<int>(mouseX) + pitch / 2 - 2 * kScale,
                      static_cast<int>(mouseY) + pitch / 2 - 2 * kScale);
    }
}

bool EnchantScreen::mouseClicked(double mouseX, double mouseY, int button) {
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    const bool insidePanel =
        mouseX >= panelX && mouseX < panelX + kPanelW * kScale &&
        mouseY >= panelY && mouseY < panelY + kPanelH * kScale;
    if (!insidePanel) {
        // Java ContainerScreen: click outside drops the cursor stack.
        if (!cursorStack_.isEmpty() && onDropStack_) {
            onDropStack_(cursorStack_);
            cursorStack_ = inventory::ItemStack();
        }
        return true;
    }
    // Offer buttons: left-click only, server validates costs.
    if (button == 0) {
        const int offer = offerAt(mouseX, mouseY);
        if (offer >= 0) {
            if (offerEnabled(offer) && onEnchant_) onEnchant_(offer);
            return true;
        }
    }
    int kind = -1;
    const int slot = slotAt(mouseX, mouseY, &kind);
    if (kind == 0 || kind == 1) {
        if (button == 0 || button == 1) activateEnchantSlot(kind, button);
        return true;
    }
    if (kind == 2 && slot >= 0) {
        if (button == 0 || button == 1) activateInvSlot(slot, button);
        return true;
    }
    return false;
}

bool EnchantScreen::keyPressed(int key) {
    // Q throws one item from the hovered slot; Ctrl+Q throws the stack —
    // Java SlotActionType.THROW. Ignored while the cursor holds a stack.
    if (key == GLFW_KEY_Q && cursorStack_.isEmpty()) {
        int kind = -1;
        const int slot = slotAt(lastMouseX_, lastMouseY_, &kind);
        if (kind >= 0 && (kind <= 1 || slot >= 0)) {
            const bool all =
                Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_CONTROL) ||
                Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_CONTROL);
            dropHoveredStack(all);
            return true;
        }
    }
    // Number keys swap the hovered inventory slot with a hotbar slot
    // (Java handleHotbarKeyPressed / SWAP), like AbstractInventoryScreen.
    if (inventory_ && cursorStack_.isEmpty() &&
        key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        int kind = -1;
        const int slot = slotAt(lastMouseX_, lastMouseY_, &kind);
        if (kind == 2 && slot >= 0) {
            const int hotbar = key - GLFW_KEY_1;
            const inventory::ItemStack a = inventory_->getSlotByIndex(slot);
            const inventory::ItemStack b = inventory_->getSlotByIndex(hotbar);
            inventory_->setSlotByIndex(slot, b);
            inventory_->setSlotByIndex(hotbar, a);
            syncInvSlot(slot);
            syncInvSlot(hotbar);
            return true;
        }
    }
    // ESC/E close like Java's ContainerScreen.removed: a cursor stack
    // drops as an item entity, then onClose_ sends GuiClose so the
    // server returns the enchanting slots' contents.
    if (key == GLFW_KEY_ESCAPE || key == GLFW_KEY_E) {
        if (!cursorStack_.isEmpty() && onDropStack_)
            onDropStack_(cursorStack_);
        cursorStack_ = inventory::ItemStack();
        if (onClose_) onClose_();
        return true;
    }
    return Client::Gui::Screen::keyPressed(key);
}

} // namespace Client::Gui::Screens::InGame
