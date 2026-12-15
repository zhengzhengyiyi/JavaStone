#include "client/gui/screen/ingame/CreativeInventoryScreen.h"

#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace Client::Gui::Screens::InGame {

namespace {

// Mirrors Java's ItemGroup.GROUPS: 12 tabs in index order. column = index % 6,
// top row = index < 6, special (right-edge) tabs are column 5.
struct ItemTab {
    const char* label;
    int iconItem;          // representative item drawn on the tab
    const char* panelTexture; // suffix of tab_<name>.png
    const char* const* tabKeys; // accepted ItemRegistry creativeTab values
    int tabKeyCount;
};

constexpr const char* kBuildingKeys[] = {"building", "nature"};
constexpr const char* kDecorationsKeys[] = {"decorations"};
constexpr const char* kRedstoneKeys[] = {"redstone"};
constexpr const char* kTransportKeys[] = {"transport"};
constexpr const char* kMiscKeys[] = {"misc"};
constexpr const char* kFoodKeys[] = {"food"};
constexpr const char* kToolsKeys[] = {"tools"};
constexpr const char* kCombatKeys[] = {"combat"};
constexpr const char* kBrewingKeys[] = {"brewing"};

const ItemTab kTabs[] = {
    // index 0: building_blocks
    {"Building Blocks", 9,   "items",        kBuildingKeys,    2},
    // index 1: decorations
    {"Decorations",      343, "items",        kDecorationsKeys, 1},
    // index 2: redstone
    {"Redstone",         103, "items",        kRedstoneKeys,    1},
    // index 3: transportation
    {"Transportation",   285, "items",        kTransportKeys,   1},
    // index 4: hotbar (special content: current hotbar)
    {"Hotbar",           56,  "items",        nullptr,          0},
    // index 5: search (special: text filter over all items)
    {"Search",           170, "item_search",  nullptr,          0},
    // index 6: misc / materials
    {"Miscellaneous",    278, "items",        kMiscKeys,        1},
    // index 7: food
    {"Food",             108, "items",        kFoodKeys,        1},
    // index 8: tools
    {"Tools",            156, "items",        kToolsKeys,       1},
    // index 9: combat
    {"Combat",           175, "items",        kCombatKeys,      1},
    // index 10: brewing
    {"Brewing",          345, "items",        kBrewingKeys,     1},
    // index 11: inventory (player inventory + 3D model, no scrollbar)
    {"Inventory",        309, "inventory",    nullptr,          0},
};
constexpr int kTabCount = static_cast<int>(sizeof(kTabs) / sizeof(kTabs[0]));

constexpr int kContainerW = 195;
constexpr int kContainerH = 136;
constexpr char kTabsTexture[] = "minecraft/textures/gui/container/creative_inventory/tabs.png";

std::string lowercase(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

} // namespace

CreativeInventoryScreen::CreativeInventoryScreen(
    std::shared_ptr<inventory::PlayerInventory> inventory,
    SlotChangedCallback onSlotChanged,
    CloseCallback onClose,
    SlotClickCallback onSlotClick,
    DropStackCallback onDropStack)
    : AbstractInventoryScreen("", std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              true, std::move(onSlotClick),
                              std::move(onDropStack)) {
}

void CreativeInventoryScreen::init(int width, int height) {
    Screen::init(width, height);
    scale_ = guiScale();
    panelW_ = panelWidth();
    panelX_ = (width - panelW_ * scale_) / 2;
    // Java's tab assembly spans 28px above the panel to 28px below it
    // (192 container px total); center that, not just the panel.
    panelY_ = (height - 192 * scale_) / 2 + 28 * scale_;
    slots_ = buildSlots();
}

// Container-space tab frame origin, like Java's method_2468.
namespace {
void tabFrameOrigin(int index, int& x, int& y) {
    const int column = index % 6;
    const bool topRow = index < 6;
    const bool special = column == 5;
    x = column * 28;
    if (special) {
        x = kContainerW - 28 * (6 - column);
    } else if (column > 0) {
        x += column;
    }
    y = topRow ? -28 : kContainerH - 4;
}
} // namespace

int CreativeInventoryScreen::tabAt(double mouseX, double mouseY) const {
    const int s = scale_;
    for (int i = 0; i < kTabCount; ++i) {
        int x = 0, y = 0;
        tabFrameOrigin(i, x, y);
        const int sx = panelX_ + x * s;
        const int sy = panelY_ + y * s;
        if (mouseX >= sx && mouseX < sx + 28 * s && mouseY >= sy && mouseY < sy + 32 * s) return i;
    }
    return -1;
}

bool CreativeInventoryScreen::scrollbarAt(double mouseX, double mouseY) const {
    if (selectedTab_ == kInventoryTab) return false;
    const int s = scale_;
    const int x = panelX_ + 175 * s;
    const int y = panelY_ + 18 * s;
    return mouseX >= x && mouseX < x + 12 * s && mouseY >= y && mouseY < y + 112 * s;
}

std::vector<inventory::ItemStack> CreativeInventoryScreen::itemsForSelectedTab() const {
    if (selectedTab_ == kHotbarTab) {
        std::vector<inventory::ItemStack> items;
        for (int i = 0; i < inventory::PlayerInventory::HOTBAR_SIZE; ++i) {
            const inventory::ItemStack stack = inventory_->getSlotByIndex(i);
            if (!stack.isEmpty()) items.push_back(stack);
        }
        return items;
    }
    if (selectedTab_ == kSearchTab) {
        const std::string needle = lowercase(searchText_);
        std::vector<inventory::ItemStack> items;
        for (const auto& def : inventory::ItemRegistry::all()) {
            if (needle.empty() || lowercase(def.identifier).find(needle) != std::string::npos ||
                lowercase(def.displayName).find(needle) != std::string::npos) {
                items.emplace_back(def.id, 64);
            }
        }
        appendEnchantedBookVariants(items, needle);
        return items;
    }
    const ItemTab& tab = kTabs[selectedTab_];
    std::vector<inventory::ItemStack> items;
    for (const auto& def : inventory::ItemRegistry::all()) {
        for (int i = 0; i < tab.tabKeyCount; ++i) {
            if (def.creativeTab == tab.tabKeys[i]) {
                items.emplace_back(def.id, 64);
                break;
            }
        }
    }
    appendEnchantedBookVariants(items, "");
    return items;
}

void CreativeInventoryScreen::appendEnchantedBookVariants(
    std::vector<inventory::ItemStack>& items, const std::string& needle) const {
    using enchantment::Target;
    const enchantment::Target kToolsMask =
        Target::DIGGER | Target::FISHING_ROD | Target::BREAKABLE;
    const enchantment::Target kCombatMask =
        Target::ARMOR | Target::ARMOR_HEAD | Target::ARMOR_CHEST |
        Target::ARMOR_LEGS | Target::ARMOR_FEET | Target::BOW | Target::SWORD |
        Target::WEARABLE | Target::BREAKABLE | Target::TRIDENT |
        Target::CROSSBOW;
    const auto* bookDef =
        inventory::ItemRegistry::byIdentifier("minecraft:enchanted_book");
    if (!bookDef) return;

    const bool isSearch = selectedTab_ == kSearchTab;
    const bool isTools = selectedTab_ == 8;   // kTabs[8] = Tools
    const bool isCombat = selectedTab_ == 9;  // kTabs[9] = Combat
    if (!isSearch && !isTools && !isCombat) return;

    for (int id = 0; id < enchantment::COUNT; ++id) {
        const enchantment::Def& def = enchantment::def(id);
        const Target type = enchantment::enchantmentType(id);
        // Java containsEnchantments: tab lists the enchant's type; ALL
        // (our NONE) only matches tabs that list EnchantmentTarget.ALL —
        // TOOLS does, COMBAT doesn't.
        bool matches;
        if (isSearch) {
            matches = true;
        } else if (type == Target::NONE) {
            matches = isTools; // Java ALL type -> TOOLS group only
        } else {
            const Target mask = isTools ? kToolsMask : kCombatMask;
            matches = enchantment::hasTarget(mask, type);
        }
        if (!matches) continue;

        if (!isSearch) {
            // Tab (TOOLS/COMBAT): Java adds one book per enchant at its
            // maximum level only.
            inventory::ItemStack book(bookDef->id, 1);
            enchantment::addStoredEnchantment(book, id, def.maxLevel);
            items.push_back(book);
            continue;
        }
        if (needle.empty()) {
            // SEARCH with empty text: every level 1..maxLevel.
            for (int level = 1; level <= def.maxLevel; ++level) {
                inventory::ItemStack book(bookDef->id, 1);
                enchantment::addStoredEnchantment(book, id, level);
                items.push_back(book);
            }
        } else {
            // Search text: Java's tooltip index matches enchant names.
            std::string name = enchantment::def(id).name;
            for (char& c : name) if (c == '_') c = ' ';
            const bool hit = lowercase(name).find(needle) != std::string::npos ||
                lowercase("enchanted book").find(needle) != std::string::npos;
            if (!hit) continue;
            for (int level = 1; level <= def.maxLevel; ++level) {
                inventory::ItemStack book(bookDef->id, 1);
                enchantment::addStoredEnchantment(book, id, level);
                items.push_back(book);
            }
        }
    }
}

int CreativeInventoryScreen::maxScrollRows() const {
    if (selectedTab_ == kInventoryTab) return 0;
    const int rows = (static_cast<int>(itemsForSelectedTab().size()) + 8) / 9;
    return std::max(0, rows - visibleGridRows());
}

float CreativeInventoryScreen::scrollPosition() const {
    const int maxScroll = maxScrollRows();
    if (maxScroll <= 0) return 0.0f;
    return static_cast<float>(std::clamp(scrollOffset_, 0, maxScroll)) / maxScroll;
}

void CreativeInventoryScreen::setScrollPosition(float position) {
    const int maxScroll = maxScrollRows();
    scrollOffset_ = std::clamp(static_cast<int>(std::lround(position * maxScroll)), 0, maxScroll);
    slots_ = buildSlots();
}

std::vector<AbstractInventoryScreen::SlotRect> CreativeInventoryScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    if (selectedTab_ == kInventoryTab) {
        // Java's INVENTORY tab: offhand at (35,20), the 27 main-inventory
        // slots at (9+l*18, 54+m*18) and the hotbar at y=112. Armor slots
        // form a 2x2 around the player model — Java positions container
        // slots 5-8 (head..feet) at (54+l*54, 6+m*27).
        slots.push_back({inventory::PlayerInventory::OFFHAND_INDEX, 0, 35, 20});
        slots.push_back({inventory::PlayerInventory::ARMOR_BASE + 0, 0, 54, 6});
        slots.push_back({inventory::PlayerInventory::ARMOR_BASE + 1, 0, 54, 33});
        slots.push_back({inventory::PlayerInventory::ARMOR_BASE + 2, 0, 108, 6});
        slots.push_back({inventory::PlayerInventory::ARMOR_BASE + 3, 0, 108, 33});
        for (int i = 0; i < 27; ++i) {
            slots.push_back({9 + i, 0, 9 + (i % 9) * 18, 54 + (i / 9) * 18});
        }
    } else {
        // Scrollable creative grid: 9 columns x 5 visible rows at (9,18).
        const std::vector<inventory::ItemStack> items = itemsForSelectedTab();
        const int maxScroll = std::max(0, (static_cast<int>(items.size()) + 8) / 9 - visibleGridRows());
        const int startRow = std::min(scrollOffset_, maxScroll);
        for (int row = startRow; row < startRow + visibleGridRows(); ++row) {
            for (int col = 0; col < 9; ++col) {
                const int index = row * 9 + col;
                if (index >= static_cast<int>(items.size())) break;
                SlotRect slot{-1, items[index].item,
                              9 + col * 18, 18 + (row - startRow) * 18,
                              items[index]};
                slots.push_back(slot);
            }
        }
    }
    // The player hotbar is present on every creative tab (Java CreativeContainer).
    for (int i = 0; i < inventory::PlayerInventory::HOTBAR_SIZE; ++i) {
        slots.push_back({i, 0, 9 + i * 18, 112});
    }
    return slots;
}

bool CreativeInventoryScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button == 0) {
        const int tab = tabAt(mouseX, mouseY);
        if (tab >= 0) {
            if (tab != selectedTab_) {
                selectedTab_ = tab;
                scrollOffset_ = 0;
                searchText_.clear();
            }
            slots_ = buildSlots();
            return true;
        }
        if (scrollbarAt(mouseX, mouseY)) {
            scrollbarDragging_ = maxScrollRows() > 0;
            if (scrollbarDragging_) {
                // Java: scrollPosition = (mouseY - trackTop - 7.5) / (112 - 15)
                const float p = (static_cast<float>(mouseY) - (panelY_ + 18 * scale_) - 7.5f * scale_) /
                                (97.0f * scale_);
                setScrollPosition(std::clamp(p, 0.0f, 1.0f));
                return true;
            }
        }
    }
    return AbstractInventoryScreen::mouseClicked(mouseX, mouseY, button);
}

void CreativeInventoryScreen::quickMoveSlot(int slotIndex) {
    // Creative template slots (slotIndex < 0) aren't real inventory slots.
    if (slotIndex < 0) return;
    // Armor/offhand equipment branches, same as the survival inventory.
    if (quickMoveEquipment(slotIndex)) return;
    // Only the INVENTORY tab exposes the main-inventory region; elsewhere
    // shift-clicking the hotbar has nowhere Java-accurate to go.
    if (selectedTab_ != kInventoryTab) return;
    if (slotIndex >= inventory::PlayerInventory::ARMOR_BASE) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    const bool fromHotbar =
        slotIndex < inventory::PlayerInventory::HOTBAR_SIZE;
    const auto leftover = fromHotbar
        ? moveStackToSlots(stack, 9, 36)
        : moveStackToSlots(stack, 0, 9);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
}

bool CreativeInventoryScreen::mouseScrolled(double amount) {
    if (selectedTab_ == kInventoryTab) return false;
    scrollOffset_ = std::clamp(scrollOffset_ + (amount > 0 ? -1 : 1), 0, maxScrollRows());
    slots_ = buildSlots();
    return true;
}

bool CreativeInventoryScreen::mouseMoved(double mouseX, double mouseY) {
    if (scrollbarDragging_) {
        const float p = (static_cast<float>(mouseY) - (panelY_ + 18 * scale_) - 7.5f * scale_) /
                        (97.0f * scale_);
        setScrollPosition(std::clamp(p, 0.0f, 1.0f));
        return true;
    }
    // Delegate to the base so hoveredViewIndex_ tracks the slot under the
    // cursor — the 1-9 swap and Q-drop keys depend on it.
    return AbstractInventoryScreen::mouseMoved(mouseX, mouseY);
}

bool CreativeInventoryScreen::mouseReleased(double mouseX, double mouseY, int button) {
    scrollbarDragging_ = false;
    // Must reach AbstractInventoryScreen: it resolves armed quick-craft
    // drags (dragActive_) into clicks/distributions. Calling Screen::
    // directly leaves dragActive_ stuck and swallows every later click.
    return AbstractInventoryScreen::mouseReleased(mouseX, mouseY, button);
}

bool CreativeInventoryScreen::keyPressed(int key) {
    if (selectedTab_ == kSearchTab) {
        // The search box consumes all keys while active (like Java's focused
        // TextFieldWidget): ESC closes, Backspace edits, everything else is
        // typed through charTyped.
        if (key == GLFW_KEY_ESCAPE) {
            requestClose();
        } else if (key == GLFW_KEY_BACKSPACE && !searchText_.empty()) {
            searchText_.pop_back();
            slots_ = buildSlots();
        }
        return true;
    }
    return AbstractInventoryScreen::keyPressed(key);
}

bool CreativeInventoryScreen::charTyped(char character) {
    if (selectedTab_ == kSearchTab && character >= 32 && searchText_.size() < 50) {
        searchText_ += character;
        slots_ = buildSlots();
        return true;
    }
    return Screen::charTyped(character);
}

namespace {

// Draws one tab frame from tabs.png plus its item icon, like Java's
// method_2468. Coordinates are container-space offsets from the panel.
void drawTabFrame(const DrawContext& context, int index, bool selected,
                  int panelX, int panelY, int scale) {
    if (!context.image) return;
    const int column = index % 6;
    const bool topRow = index < 6;
    int x = 0, y = 0;
    tabFrameOrigin(index, x, y);
    int v = selected ? 32 : 0;
    if (!topRow) v += 64;
    context.image(kTabsTexture,
                  panelX + x * scale, panelY + y * scale, 28 * scale, 32 * scale,
                  column * 28, v, 28, 32, 256, 256, 0xffffffffu);
    // Tab icon: 16x16 item at (x+6, y+9) for top tabs, (x+6, y+7) for bottom.
    const int iconX = panelX + (x + 6) * scale;
    const int iconY = panelY + (y + 8 + (topRow ? 1 : -1)) * scale;
    AbstractInventoryScreen::drawItemIcon(
        context, inventory::ItemStack(kTabs[index].iconItem, 1), iconX, iconY, 16 * scale);
}

} // namespace

void CreativeInventoryScreen::drawBackground(const DrawContext& context) const {
    if (!context.image) return;
    const int s = scale_;
    // Unselected tabs first; the selected tab frame is drawn last so it
    // overlaps the panel edge, like Java.
    for (int i = 0; i < kTabCount; ++i) {
        if (i != selectedTab_) drawTabFrame(context, i, false, panelX_, panelY_, s);
    }
    // Selected tab's panel texture (tab_items / tab_item_search / tab_inventory).
    const std::string panelTexture =
        std::string("minecraft/textures/gui/container/creative_inventory/tab_") +
        kTabs[selectedTab_].panelTexture + ".png";
    context.image(panelTexture, panelX_, panelY_, kContainerW * s, kContainerH * s,
                  0, 0, kContainerW, kContainerH, 256, 256, 0xffffffffu);
    // Scrollbar thumb at x+175, y+18 (12x15), like Java.
    if (selectedTab_ != kInventoryTab) {
        const int thumbX = panelX_ + 175 * s;
        const int thumbY = panelY_ + 18 * s + static_cast<int>(95 * s * scrollPosition());
        context.image(kTabsTexture, thumbX, thumbY, 12 * s, 15 * s,
                      maxScrollRows() > 0 ? 232 : 244, 0, 12, 15, 256, 256, 0xffffffffu);
    }
    drawTabFrame(context, selectedTab_, true, panelX_, panelY_, s);
    // Enlarged search field across the top of the panel on the search tab:
    // a bordered box from container (12,3) sized 152x14, above the item grid.
    if (selectedTab_ == kSearchTab) {
        const int fx = panelX_ + 12 * s;
        const int fy = panelY_ + 3 * s;
        const int fw = 152 * s; // right edge at container x=164, clear of the tab frame (x>=167)
        const int fh = 14 * s;
        if (context.fill) {
            context.fill(fx, fy, fw, fh, 0xFFAAAAAAu);                    // border
            context.fill(fx + s, fy + s, fw - 2 * s, fh - 2 * s, 0xC0000000u); // bg
        }
        if (context.clippedText) {
            const bool cursor = std::fmod(glfwGetTime(), 1.0) < 0.8;
            const std::string text = searchText_ + (cursor ? "_" : "");
            context.clippedText(text, fx + 4 * s, fy + 3 * s, 0xFFFFFFFFu, s,
                                fx + s, fy + s, fw - 2 * s, fh - 2 * s);
        }
    }
}

} // namespace Client::Gui::Screens::InGame
