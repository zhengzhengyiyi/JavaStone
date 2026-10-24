#pragma once

#include "client/gui/Screen.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Client {
class MinecraftClient;
}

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
};

class SingleplayerScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    using SelectHandler = std::function<void(const LevelSummary&)>;
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;

    explicit SingleplayerScreen(BackHandler backHandler = {}, SelectHandler selectHandler = {},
                                OpenScreenHandler openScreenHandler = {}, MinecraftClient* client = nullptr);

    void setSelf(std::shared_ptr<Screen> self);
    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void removed() override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;

    const std::vector<LevelSummary>& getLevels() const;

protected:
    void initWidgets() override;

private:
    void loadLevels();
    void scanSavesDirectory();
    LevelSummary parseLevelDat(const std::filesystem::path& levelDatPath);
    void selectLevel(int index);
    void createNewWorld();
    void editWorld();
    void deleteWorld();
    void recreateWorld();
    void playSelectedWorld();

    BackHandler backHandler_;
    SelectHandler selectHandler_;
    OpenScreenHandler openScreenHandler_;
    MinecraftClient* client_;
    std::weak_ptr<Screen> self_;
    std::vector<LevelSummary> levels_;
    int selectedIndex_ = -1;
    int scrollOffset_ = 0;
    std::filesystem::path savesDirectory_;
    bool needsReload_ = true;
};

}
