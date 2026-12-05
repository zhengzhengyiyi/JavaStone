#pragma once

#include "client/gui/Screen.h"
#include "inventory/ItemStack.h"
#include "inventory/PlayerInventory.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"

#include <functional>
#include <memory>

namespace Client::Gui::Screens::InGame {

/**
 * EnchantScreen — port of Java's EnchantingScreen for the private
 * protocol. Container is 176x166 like Java's EnchantingTableContainer:
 * item slot at (15,47), lapis slot at (35,47), three offer buttons at
 * (60, 14+19*i) sized 108x19, player inventory at y=84/142.
 *
 * The server owns the offers (OpenEnchantingTableS2CPacket refreshes on
 * every slot change); this screen mirrors Java's click rules: clicking
 * an offer sends EnchantItemC2SPacket, slot edits send
 * SetEnchantingSlotC2SPacket / SetInventorySlotC2SPacket.
 */
class EnchantScreen final : public Client::Gui::Screen {
public:
    using EnchantSlotCallback =
        std::function<void(int slot, const inventory::ItemStack& stack)>;
    using EnchantCallback = std::function<void(int buttonIndex)>;
    using InvSlotCallback =
        std::function<void(int slotIndex, const inventory::ItemStack& stack)>;
    using DropStackCallback =
        std::function<void(const inventory::ItemStack& stack)>;

    EnchantScreen(std::string title,
                  std::shared_ptr<inventory::PlayerInventory> inventory,
                  EnchantSlotCallback onEnchantSlot,
                  EnchantCallback onEnchant,
                  InvSlotCallback onInvSlot,
                  DropStackCallback onDropStack,
                  std::function<void()> onClose);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX,
                double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return true; }
    bool pausesGame() const override { return false; }

    // Live update from the server (Java sendContentUpdates).
    void setState(const network::packet::s2c::play::
                      OpenEnchantingTableS2CPacket& packet);

private:
    // Slot hit-testing: returns kind via out param — 0 = enchant item
    // slot, 1 = lapis slot, 2 = player inventory (unified index 0-35).
    int slotAt(double mouseX, double mouseY, int* kind) const;
    int invSlotAt(double mouseX, double mouseY) const;
    int offerAt(double mouseX, double mouseY) const; // 0..2 or -1

    void activateEnchantSlot(int slot, int button);
    void activateInvSlot(int slotIndex, int button);
    void syncEnchantSlot(int slot);
    void syncInvSlot(int slotIndex);
    void dropHoveredStack(bool all);
    void drawCount(const DrawContext& context, const char* text,
                   int rightX, int bottomY) const;
    bool offerEnabled(int i) const;

    std::shared_ptr<inventory::PlayerInventory> inventory_;
    EnchantSlotCallback onEnchantSlot_;
    EnchantCallback onEnchant_;
    InvSlotCallback onInvSlot_;
    DropStackCallback onDropStack_;
    std::function<void()> onClose_;
    inventory::ItemStack cursorStack_;
    double lastMouseX_ = 0.0;
    double lastMouseY_ = 0.0;

    // Server-authoritative container state (mirrored locally for
    // responsiveness; the update packet overwrites on every change).
    inventory::ItemStack enchantItem_;
    inventory::ItemStack enchantLapis_;
    network::packet::s2c::play::OpenEnchantingTableS2CPacket::Offer offers_[3];
    int xpLevel_ = 0;

    // Java EnchantingScreen/EnchantingTableContainer geometry (container
    // pixels, 176x166 panel).
    static constexpr int kPanelW = 176;
    static constexpr int kPanelH = 166;
    static constexpr int kScale = 3;
    static constexpr int kItemSlotX = 15;
    static constexpr int kItemSlotY = 47;
    static constexpr int kLapisSlotX = 35;
    static constexpr int kLapisSlotY = 47;
    static constexpr int kOfferX = 60;
    static constexpr int kOfferY = 14;
    static constexpr int kOfferW = 108;
    static constexpr int kOfferH = 19;
    static constexpr int kOfferStep = 19;
    static constexpr int kInvX = 8;
    static constexpr int kInvTopY = 84;
    static constexpr int kHotbarY = 142;
};

} // namespace Client::Gui::Screens::InGame
