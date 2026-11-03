#pragma once

#include "client/GameOptions.h"
#include "client/IntegratedGameSession.h"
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

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace Render { class Window; }
namespace Client::Gui { class InGameScreen; }
namespace Client::Gui { struct MultiplayerJoinData; }
namespace network { class ClientConnection; }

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
    // Defers a screen transition to the next frame so it is safe to call
    // from inside a callback that is owned by the current screen.
    void scheduleScreen(std::function<void()> action);
    std::shared_ptr<Gui::Screen> getCurrentScreen() const;
    void setOverlay(std::shared_ptr<Gui::Overlay> overlay);
    std::shared_ptr<Gui::Overlay> getOverlay() const;
    int getScreenWidth() const { return screenWidth_; }
    int getScreenHeight() const { return screenHeight_; }

private:
    void showTitleScreen(Render::Window& window);
    void showInGameScreen(Render::Window& window,
                          std::int64_t worldSeed,
                          double spawnX, double spawnY, double spawnZ,
                          const std::string& worldName = "",
                          const std::string& gameMode = "survival",
                          const std::string& saveId = "");
    // Build the in-game screen for a multiplayer session driven by a real TCP
    // socket connection (Direct Connect). The world is fetched from the server
    // over the socket instead of the in-memory bridge used by singleplayer.
    void showMultiplayerInGameScreen(Render::Window& window,
                                     std::shared_ptr<network::ClientConnection> connection,
                                     const Gui::MultiplayerJoinData& join);

    MainArguments arguments_;
    GameOptions gameOptions_;
    std::filesystem::path assetRoot_;   // set in run(), used by showInGameScreen()
    std::shared_ptr<Texts::TranslationStorage> translationStorage_;
    std::shared_ptr<Gui::Screen> currentScreen_;
    std::shared_ptr<Gui::Overlay> overlay_;
    // Kept alive so the pause menu can render the world behind it
    std::weak_ptr<Gui::InGameScreen> activeInGameScreen_;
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
    std::shared_ptr<client::IntegratedGameSession> integratedGameSession_;
    // Holds the TCP connection for the active multiplayer game so it outlives
    // the ConnectScreen that established it. Singleplayer uses the in-memory
    // session above instead.
    std::shared_ptr<network::ClientConnection> multiplayerConnection_;
    // Screen action deferred to the top of the next loop iteration to avoid
    // destroying the screen that owns the currently-executing callback.
    std::function<void()> pendingScreenAction_;
};

}
