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
#include "world/Dimension.h"
#include "world/WorldSaveHandler.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace Render { class Window; }
namespace Client::Gui { class InGameScreen; }
namespace client::remote { class RemoteControlServer; }
namespace Client::Gui { struct MultiplayerJoinData; }
namespace network { class ClientConnection; struct WorldSnapshot; }
namespace world { class WorldSaveHandler; struct SavedPlayerPosition; struct SavedWorldMetadata;
                 enum class Dimension; class WorldGenProgressTracker; }

namespace Client {

// Everything showInGameScreen needs after the world-entry preparation
// (level.dat read, spawn-chunk load/generate, safe-spawn search, first
// save). Produced on a worker thread while LevelLoadingScreen reports
// progress, then consumed on the render thread — mirrors Java splitting
// IntegratedServer load (progress-tracked) from client join.
struct PreparedWorldJoin {
    std::shared_ptr<world::WorldSaveHandler> saveHandler;
    std::shared_ptr<network::WorldSnapshot> snapshot;
    std::int64_t worldSeed = 0;
    double worldSpawnX = 0.0, worldSpawnY = 0.0, worldSpawnZ = 0.0;
    double playerX = 0.0, playerY = 0.0, playerZ = 0.0;
    float playerYaw = 0.0f, playerPitch = 0.0f;
    std::shared_ptr<world::SavedPlayerPosition> savedPosition;
    world::Dimension playerDimension = world::Dimension::Overworld;
    std::string playerUuid;
    std::string levelName;
    std::string selectedGameMode;
    int clientViewDistance = 0;
    int difficulty = 2;
    bool hardcore = false;
    bool hasWorldMetadata = false;
    // level.dat metadata for this join — creation options for new worlds,
    // the parsed Data compound for existing ones. configureAutosave uses it
    // to restore time/weather/gamerules (Java LevelProperties).
    world::SavedWorldMetadata savedMeta;
    std::filesystem::path worldDir;
};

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
    // Phase 1 of world entry (no GL): level.dat read, initial chunk
    // load/generate, safe-spawn search, first save. Runs on a worker
    // thread while LevelLoadingScreen shows live progress.
    PreparedWorldJoin prepareWorldJoin(std::int64_t worldSeed,
                                       double spawnX, double spawnY, double spawnZ,
                                       const std::string& worldName,
                                       const std::string& gameMode,
                                       const std::string& saveId,
                                       world::WorldGenProgressTracker* progress,
                                       // Java CreateWorldScreen options for a
                                       // brand-new world; nullptr for joins.
                                       const world::WorldCreationOptions* creation = nullptr);
    // Phase 2: GL init + integrated session + InGameScreen (render thread).
    void showPreparedWorldScreen(Render::Window& window, PreparedWorldJoin prepared);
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
    // Localhost script/agent control channel (--remote-control). Null when
    // the flag is not passed; socket threads only queue lines, all game
    // interaction happens on the render thread via InGameScreen::tick.
    std::unique_ptr<client::remote::RemoteControlServer> remoteControl_;
    // Set once the window exists; lets remote `quit` close it from tick().
    std::function<void()> remoteQuitHook_;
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
