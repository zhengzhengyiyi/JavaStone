#pragma once

#include "client/gui/Screen.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace Client::Gui {

/**
 * Port of Java's net.minecraft.client.gui.screen.StatsScreen: a three-tab
 * statistics screen (General custom stats, Items with clickable sortable
 * stat columns, Mobs killed/killed-by) backed by stat::StatHandler.
 * Unlike Java there is no server stats download — the client records its
 * own stats locally, so the lists render immediately.
 */
class StatsScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    // Java StatsScreen.init sends ClientStatusC2SPacket REQUEST_STATS so the
    // server pushes StatisticsS2CPacket; null for local/singleplayer play.
    using StatsRequestHandler = std::function<void()>;

    explicit StatsScreen(BackHandler backHandler = {},
                         StatsRequestHandler onRequestStats = {});

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return false; }

private:
    enum class Tab { General = 0, Items = 1, Mobs = 2 };

    void initWidgets();
    void buildEntries();
    void resortItems();
    int itemStatValue(int itemId, int column) const;
    void selectTab(Tab tab);

    int rowWidth() const;
    int scrollbarX() const;
    int headerHeight() const { return tab_ == Tab::Items ? 20 : 0; }
    int itemHeight() const;
    int rowCount() const;
    int maxScroll() const;
    int rowLeft() const { return uiWidth_ / 2 - rowWidth() / 2 + 2; }
    int listTop() const { return 32; }
    int listBottom() const { return uiHeight_ - 64; }
    double scrollAmount() const { return scroll_[static_cast<int>(tab_)]; }
    void setScroll(double amount);
    int rowTop(int index) const;
    int entryIndexAt(double mouseX, double mouseY) const;
    int headerColumnAt(double mouseX) const;

    void renderList(const DrawContext& context, double mouseX, double mouseY) const;
    void renderItemsHeader(const DrawContext& context, double mouseX) const;
    void renderGeneralRow(const DrawContext& context, int index, int rowX, int rowY) const;
    void renderItemRow(const DrawContext& context, int index, int rowX, int rowY) const;
    void renderMobRow(const DrawContext& context, int index, int rowX, int rowY) const;
    void renderTooltip(const DrawContext& context, double mouseX, double mouseY) const;
    DrawContext virtualContext(const DrawContext& context) const;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    BackHandler backHandler_;
    StatsRequestHandler onRequestStats_;
    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;

    Tab tab_ = Tab::General;
    std::array<double, 3> scroll_{};
    std::array<int, 3> selected_{-1, -1, -1};

    // Items tab data: item ids sorted by the active comparator.
    std::vector<int> itemRows_;
    int sortColumn_ = -1;   // 0..5 into kItemColumns; -1 = unsorted
    int sortDir_ = 0;       // -1 descending, 1 ascending (Java field_18760)
    bool hasItems_ = false;

    struct MobRow {
        std::string identifier;
        std::string name;
        int killed = 0;
        int killedBy = 0;
    };
    std::vector<MobRow> mobRows_;
    bool hasMobs_ = false;
};

} // namespace Client::Gui
