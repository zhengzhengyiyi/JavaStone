#pragma once

#include "client/gui/Screen.h"
#include "client/gui/AdvancementStore.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Client::Gui {

/**
 * Port of Java's net.minecraft.client.gui.screen.advancement.AdvancementsScreen
 * (+ AdvancementTab / AdvancementWidget / AdvancementTabType): the pause-menu
 * "Advancements" tab browser. Renders the server-sent advancement registry as
 * tabs (story/adventure/husbandry fill ABOVE then BELOW, nether/end fill LEFT
 * then RIGHT) with a draggable node tree, hover progress tooltips and the
 * tab-switch / screen-close AdvancementTabC2SPacket reporting.
 */
class AdvancementsScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    // Mirrors ClientAdvancementManager.selectTab: hasTab=true sends
    // OPENED_TAB with tabId, hasTab=false sends CLOSED_SCREEN.
    using TabSelectHandler = std::function<void(bool hasTab, const std::string& tabId)>;

    AdvancementsScreen(std::shared_ptr<AdvancementStore> store, int guiScale = 0,
                      BackHandler backHandler = {},
                      TabSelectHandler onSelectTab = {});

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseMoved(double mouseX, double mouseY) override;
    bool mouseReleased(double mouseX, double mouseY, int button) override;
    void removed() override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return false; }

private:
    struct WidgetNode {
        const AdvancementStore::Entry* entry = nullptr;
        int xPos = 0;
        int yPos = 0;
        WidgetNode* parent = nullptr;
        std::vector<WidgetNode*> children;
        std::string title;                    // trimmed to 163
        std::vector<std::string> descLines;
        std::string fraction;                 // "n/m" or ""
        int fracWidth = 0;
        int barWidth = 0;                     // field_2715
    };

    struct Tab {
        std::string rootId;
        const AdvancementStore::Entry* rootEntry = nullptr;
        int type = 0;        // 0 ABOVE, 1 BELOW, 2 LEFT, 3 RIGHT
        int indexInType = 0; // index within the type (0..count-1)
        std::vector<std::unique_ptr<WidgetNode>> storage;
        std::vector<WidgetNode*> widgets;     // creation order (hit tests)
        std::vector<WidgetNode*> drawOrder;   // DFS preorder from the root
        WidgetNode* rootWidget = nullptr;
        double scrollX = 0.0;                 // field_2690
        double scrollY = 0.0;                 // field_2689
        bool scrollInitialized = false;       // field_2683
        int minX = 0, maxX = 0, minY = 0, maxY = 0; // widget bounds
        float hoverFade = 0.0f;               // field_2688
    };

    void rebuild(const DrawContext& context);
    void selectTab(int index, bool notify);
    int tabAt(double mouseX, double mouseY) const;
    void scrollTab(Tab& tab, double dx, double dy);
    void drawTree(const DrawContext& context, Tab& tab, int treeX, int treeY,
                  double mouseX, double mouseY);
    void drawWidgetTooltip(const DrawContext& context, const WidgetNode& node,
                           int scrollX, int scrollY, int winX,
                           int screenWidth) const;
    void drawTabTooltip(const DrawContext& context, const Tab& tab,
                        double mouseX, double mouseY) const;
    DrawContext virtualContext(const DrawContext& context) const;
    int textWidth(const DrawContext& context, const std::string& text) const;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    std::shared_ptr<AdvancementStore> store_;
    BackHandler backHandler_;
    TabSelectHandler onSelectTab_;
    int guiScale_ = 0;
    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
    std::uint64_t builtVersion_ = ~0ull;
    std::vector<Tab> tabs_;
    int selectedTab_ = -1;
    bool dragging_ = false;
    bool dragArmed_ = false;   // Java field_2718: first drag event is swallowed
    double dragLastX_ = 0.0;
    double dragLastY_ = 0.0;
    bool initialTabSent_ = false;
};

} // namespace Client::Gui
