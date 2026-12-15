#pragma once

#include "client/gui/Screen.h"
#include "client/item/TooltipContext.h"
#include "inventory/PlayerInventory.h"
#include "inventory/ItemStack.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.AbstractInventoryScreen.
// Base class for player-inventory screens: slot grid, cursor stack,
// click-to-move semantics and item rendering shared by InventoryScreen
// and CreativeInventoryScreen.
class AbstractInventoryScreen : public Client::Gui::Screen {
public:
    using SlotChangedCallback = std::function<void(int, const inventory::ItemStack&)>;
    using CloseCallback = std::function<void()>;
    // Fired after a click mutates a real slot: window slot index, mouse
    // button, Java SlotActionType ordinal (0 PICKUP, 1 QUICK_MOVE, 2 SWAP,
    // 3 CLONE, 4 THROW) and the cursor (carried) stack after the click —
    // exactly what Java's ClickWindowC2SPacket carries.
    using SlotClickCallback =
        std::function<void(int, int, int, const inventory::ItemStack&)>;
    // Fired when a stack leaves the cursor/screen as a dropped item entity
    // (Java's Container.close drop and SlotActionType.THROW). On the private
    // singleplayer protocol the host turns it into a DropItemStack packet;
    // on the Java protocol the server tracks the cursor itself and this is
    // left empty.
    using DropStackCallback = std::function<void(const inventory::ItemStack&)>;

    struct SlotRect {
        int slotIndex = -1;   // unified PlayerInventory index, -1 for creative sources
        int itemId = 0;       // creative source item id (slotIndex == -1)
        int x = 0;            // container-space origin
        int y = 0;
        // Full stack for creative sources that aren't plain item ids —
        // enchanted_book variants carry StoredEnchantments, the hotbar
        // tab keeps real counts. Empty means "ItemStack(itemId, 64)".
        inventory::ItemStack creativeStack;
    };

    AbstractInventoryScreen(std::string title,
                            std::shared_ptr<inventory::PlayerInventory> inventory,
                            SlotChangedCallback onSlotChanged,
                            CloseCallback onClose,
                            bool creative,
                            SlotClickCallback onSlotClick = {},
                            DropStackCallback onDropStack = {});

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    // (Screen::resize routes through init(), so layout rebuilds automatically.)
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseMoved(double mouseX, double mouseY) override;
    bool mouseReleased(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;
    bool pausesGame() const override { return false; }

    // Write a server-synced stack into a window slot. Container screens
    // (chest/furnace/crafting) span container + player-inventory slots;
    // the base implementation maps directly onto PlayerInventory indices.
    virtual void setWindowStack(int windowIndex, const inventory::ItemStack& stack) {
        setSlotStack(windowIndex, stack);
    }

    // Item icon helpers shared with CreativeInventoryScreen and the HUD.
    static void drawItemIcon(const DrawContext& context, const inventory::ItemStack& stack,
                             int x, int y, int size);
    // Java ItemStack.hasGlint / renderGlint: scrolling sparkle overlay for
    // enchanted stacks. Draws over the [x,y,size] item rect.
    static void drawItemGlint(const DrawContext& context, int x, int y, int size);
    // Java ItemRenderer.renderGuiItemOverlay durability bar: 13x2 strip at
    // the item's bottom edge, black background with a green->red fill
    // scaled by remaining durability. No-op for undamaged/non-damageable
    // stacks. Draws over the [x,y,size] item rect (16px design space).
    static void drawItemDurabilityBar(const DrawContext& context,
                                      const inventory::ItemStack& stack,
                                      int x, int y, int size);
    static bool stackHasGlint(const inventory::ItemStack& stack);
    static std::string itemName(int itemId);
    // Java ItemStack.getTooltip lines: item name, enchant names (gray, red
    // for curses, roman level suffix), written-book author/generation.
    // First line may carry " xN" when includeCount is set.
    static std::vector<std::pair<std::string, unsigned int>>
    tooltipLinesFor(const inventory::ItemStack& stack, bool includeCount,
                    const client::item::TooltipContext* context = nullptr);

    // Java passes MinecraftClient.options.advancedItemTooltips into
    // ItemStack.getTooltip as a TooltipContext; MinecraftClient::openScreen
    // sets this on every inventory screen it opens.
    void setTooltipContext(const client::item::TooltipContext* context) {
        tooltipContext_ = context;
    }

protected:
    // Container-space slot layout; overridden by CreativeInventoryScreen.
    virtual std::vector<SlotRect> buildSlots() const;
    virtual int panelHeight() const;
    virtual int panelWidth() const { return 176; }
    virtual int guiScale() const { return 3; }
    virtual int visibleGridRows() const { return 0; }
    // Draws the panel background texture (inventory.png / creative tabs).
    virtual void drawBackground(const DrawContext& context) const {}
    // Whether the 3D player-model preview is shown on this screen.
    virtual bool hasPlayerModel() const { return true; }
    // Draws the 3D player-model preview inside the panel.
    void drawPlayerModel(const DrawContext& context, double mouseX, double mouseY) const;
    virtual int playerModelYOffset() const { return 0; }
    virtual int playerModelXOffset() const { return 0; }
    virtual int playerModelWidth() const { return 42; }
    virtual int playerModelHeight() const { return 74; }

    int slotAt(double mouseX, double mouseY) const; // index into slots_
    void activateSlot(int slotViewIndex, int button);
    void syncSlot(int slotIndex);
    inventory::ItemStack stackForSlot(const SlotRect& slot) const;

    // Slot storage abstraction: the base implementation maps slotIndex to
    // PlayerInventory::getSlotByIndex/setSlotByIndex; container screens
    // (chest) override to span their own slots plus the player inventory.
    virtual inventory::ItemStack getSlotStack(int slotIndex) const;
    virtual void setSlotStack(int slotIndex, const inventory::ItemStack& stack);
    // Whether this screen shows armor slots.
    virtual bool hasArmorSlots() const { return true; }
    // Window index of hotbar slot i for the number-key swap.
    virtual int hotbarWindowIndex(int hotbar) const { return hotbar; }
    // Shift+click quick-move (Java ScreenHandler.quickMoveStack): moves a
    // window slot's stack between the container region and the player
    // inventory. Each container screen maps its own slot layout; the
    // default is a no-op (plain inventory has no second region).
    virtual void quickMoveSlot(int slotIndex);
    // Java PlayerScreenHandler.transferSlot equipment branches, shared by
    // the player-inventory screens: shift-clicking an armor piece in the
    // inventory equips it (empty target slot only); shift-clicking worn
    // armor/offhand moves it back into the inventory. Returns true when
    // the click was consumed.
    bool quickMoveEquipment(int slotIndex);
    // Distributes `stack` across window slots [begin,end): merges into
    // same-item stacks first, then empty slots. Every touched slot is
    // synced; returns the leftover that did not fit.
    inventory::ItemStack moveStackToSlots(inventory::ItemStack stack,
                                          int begin, int end);
    // Java HandledScreen quick-craft (drag) support: pressing a slot
    // while the cursor holds a stack arms a drag; dragging over slots
    // collects them and releasing distributes the carried stack —
    // evenly for left-drag, one item per slot for right-drag.
    // Whether this window slot may receive dragged items at all
    // (Java Slot.canInsert): output/result slots return false.
    virtual bool canDragInsertSlot(int slotIndex) const;
    // Whether the slot can accept the current cursor stack (empty or a
    // mergeable same-item stack) — checked while collecting drag slots.
    bool canDragAcceptSlot(int slotIndex) const;
    // Shared click pipeline used by mouseClicked and by the drag
    // release fallback; forcePickup resolves the click as PICKUP even
    // when Shift is held (Java ignores Shift while the cursor is full).
    void performClick(int viewIndex, int button, bool forcePickup = false);
    void dropFromCursor(int count);
    void distributeDrag(const std::vector<int>& slotIndices, int mode);
    // Java ArmorItem.getSlotType lookup shared with subclasses.
    static int armorSlotForItemId(int itemId);
    // Closes the screen like Java's ContainerScreen.removed(): a stack held
    // on the cursor is dropped via onDropStack_ before onClose_ fires.
    void requestClose();

    int scale_ = 3;
    int panelX_ = 0;
    int panelY_ = 0;
    int panelW_ = 176;
    int scrollOffset_ = 0; // in rows

    std::shared_ptr<inventory::PlayerInventory> inventory_;
    const client::item::TooltipContext* tooltipContext_ = nullptr;
    SlotChangedCallback onSlotChanged_;
    CloseCallback onClose_;
    SlotClickCallback onSlotClick_;
    DropStackCallback onDropStack_;
    bool creative_ = false;
    inventory::ItemStack cursorStack_;
    // Quick-craft drag state (Java HandledScreen.isCursorDragging).
    bool dragActive_ = false;
    int dragButton_ = -1; // 0 = even split (left), 1 = one per slot (right)
    std::vector<int> dragSlots_;
    std::vector<SlotRect> slots_;
    int hoveredViewIndex_ = -1;
};

} // namespace Client::Gui::Screens::InGame
