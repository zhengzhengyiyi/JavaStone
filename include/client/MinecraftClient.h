#pragma once

#include "client/GameOptions.h"
#include "client/MainArguments.h"
#include "client/MusicTracker.h"
#include "client/gui/CreateWorldScreen.h"
#include "client/gui/MultiplayerScreen.h"
#include "client/gui/Overlay.h"
#include "client/gui/Screen.h"
#include "client/gui/SettingsScreen.h"
#include "client/gui/SingleplayerScreen.h"
#include "client/gui/TitleScreen.h"
#include "util/text/TranslationStorage.h"
#include "world/level/LevelInfo.h"
#include "world/level/storage/LevelStorage.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

namespace Render { class Window; }

namespace Client {

class MinecraftClient {
public:
    explicit MinecraftClient(MainArguments arguments);
    ~MinecraftClient();

    void run();
    void initialize();
    void shutdown();
    void render();
    void tick();
    void openScreen(std::shared_ptr<Gui::Screen> screen);
    std::shared_ptr<Gui::Screen> getCurrentScreen() const;
    void setOverlay(std::shared_ptr<Gui::Overlay> overlay);
    std::shared_ptr<Gui::Overlay> getOverlay() const;
    int getScreenWidth() const { return screenWidth_; }
    int getScreenHeight() const { return screenHeight_; }

    // Mirrors Java MinecraftClient.startIntegratedServer
    void startIntegratedServer(const std::string& name, const std::string& displayName,
                               world::level::LevelInfo* levelInfo);
    world::level::storage::LevelStorage& getLevelStorage() { return *levelStorage_; }

private:
    void showTitleScreen(Render::Window& window);

    MainArguments arguments_;
    GameOptions gameOptions_;
    std::unique_ptr<world::level::storage::LevelStorage> levelStorage_;
    std::shared_ptr<Texts::TranslationStorage> translationStorage_;
    std::shared_ptr<Gui::Screen> currentScreen_;
    std::shared_ptr<Gui::Overlay> overlay_;
    Gui::DrawContext drawContext_;
    int screenWidth_ = 0;
    int screenHeight_ = 0;
    double mouseX_ = 0.0;
    double mouseY_ = 0.0;
    std::chrono::steady_clock::time_point performanceSampleTime_{};
    std::uint64_t framesInSample_ = 0;
    unsigned int fps_ = 0;
    std::uint64_t memoryMegabytes_ = 0;
    bool splashScreenCompleted_ = false;
    std::shared_ptr<MusicTracker> musicTracker_;
};

}
