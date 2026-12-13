#pragma once

#include "client/gui/Screen.h"
#include "world/WorldGenSettings.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Client::Gui {

struct LevelSummary {
    std::string name;
    std::string levelId;
    std::filesystem::path directory;
    std::string gameMode;
    bool hardcore;
    bool cheatsEnabled;
    long long lastPlayed;
    int version;
    std::int64_t seed = 0;
    // Java LevelSummary loads the world's LevelProperties — the creation
    // options Re-Create prefills CreateWorldScreen with.
    int difficulty = 2;
    bool structures = true;
    bool bonusChest = false;
    world::WorldGeneratorType generatorType = world::WorldGeneratorType::Default;
    world::FlatWorldOptions flatOptions;
    world::BuffetWorldOptions buffetOptions;
    // Java WorldListWidget.Entry: <level>/icon.png rendered as the entry icon.
    bool hasIconFile = false;
};

class SingleplayerScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    using SelectHandler = std::function<void(const LevelSummary&)>;
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;
    // Called when a new world should be created and entered
    using StartNewWorldHandler = std::function<void(const world::WorldCreationOptions&)>;

    explicit SingleplayerScreen(BackHandler backHandler = {}, SelectHandler selectHandler = {},
                                OpenScreenHandler openScreenHandler = {},
                                StartNewWorldHandler startNewWorldHandler = {},
                                std::filesystem::path savesDirectory = "minecraft/saves");

    void setSelf(std::shared_ptr<Screen> self);
    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void removed() override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;

    const std::vector<LevelSummary>& getLevels() const;

protected:
    void initWidgets() override;

private:
    // WorldListWidget.filter(): rebuilds the visible entry list from levels_
    // using the current search text (case-insensitive substring match on the
    // display name or the level id, like Java).
    void filterEntries();
    void loadLevels();
    void scanSavesDirectory();
    LevelSummary parseLevelDat(const std::filesystem::path& levelDatPath);
    void selectLevel(int index);
    void createNewWorld();
    void editWorld();
    void deleteWorld();
    void recreateWorld();
    void playSelectedWorld();
    void worldSelected(bool active);

    // WorldListWidget.Entry helpers
    const LevelSummary* selectedLevel() const;
    void renderWorldList(const DrawContext& context, double mouseX, double mouseY) const;
    void renderWorldEntry(const DrawContext& context, int entryIndex, int rowX, int rowY,
                          double mouseX, double mouseY, bool hovered) const;
    int getRowLeft() const;
    int getRowWidth() const;
    int getScrollbarPosition() const;
    int getMaxScroll() const;
    double getScrollAmount() const { return scrollAmount_; }
    void setScrollAmount(double amount);
    int getEntryIndexAtPosition(double mouseX, double mouseY) const;
    int getRowTop(int entryIndex) const;
    void ensureEntryVisible(int entryIndex);
    std::string formatVersion(const LevelSummary& level) const;

    // The screen is laid out in Java's 854x480 GUI space and scaled to the
    // window like the other screens' enlarged UI. virtualContext() wraps a
    // DrawContext so draw calls can keep using virtual coordinates.
    DrawContext virtualContext(const DrawContext& context) const;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    static constexpr int kGuiWidth = 854;
    static constexpr int kGuiHeight = 480;
    static constexpr int kListTop = 48;
    static constexpr int kListBottomOffset = 64;
    static constexpr int kItemHeight = 36;
    static constexpr int kRowWidth = 270;   // EntryListWidget 220 + WorldListWidget 50
    static constexpr int kScrollbarOffset = 144; // width/2 + 124 + 20

    BackHandler backHandler_;
    SelectHandler selectHandler_;
    OpenScreenHandler openScreenHandler_;
    StartNewWorldHandler startNewWorldHandler_;
    std::weak_ptr<Screen> self_;
    std::vector<LevelSummary> levels_;
    // Indices into levels_ that pass the current search filter, mirroring the
    // Entry children of Java's WorldListWidget.
    std::vector<int> entries_;
    int selectedEntry_ = -1;
    double scrollAmount_ = 0.0;
    long long lastEntryClickTime_ = 0;
    std::shared_ptr<TextFieldWidget> searchBox_;
    std::shared_ptr<ButtonWidget> selectButton_;
    std::shared_ptr<ButtonWidget> deleteButton_;
    std::shared_ptr<ButtonWidget> editButton_;
    std::shared_ptr<ButtonWidget> recreateButton_;
    std::filesystem::path savesDirectory_;
    bool needsReload_ = true;
    float uiScale_ = 1.0f;
    int uiWidth_ = kGuiWidth;
    int uiHeight_ = kGuiHeight;
};

}
