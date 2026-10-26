#pragma once

#include "client/gui/Screen.h"
#include "network/Packets.h"
#include "render/GameRenderer.h"

#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <string>

namespace Render { class Window; }
namespace world { class WorldSaveHandler; }

namespace Client::Gui {

/**
 * The main in-game screen. Owns the GameRenderer and world snapshot, handles
 * player movement (WASD + mouse look), opens the pause menu on Escape, and
 * re-fetches terrain chunks as the player moves.
 */
class InGameScreen final : public Screen {
public:
    using ReturnToTitleCallback = std::function<void()>;
    using OpenScreenCallback    = std::function<void(std::shared_ptr<Screen>)>;

    InGameScreen(Render::Window& window,
                 std::shared_ptr<Render::GameRenderer> gameRenderer,
                 std::shared_ptr<network::WorldSnapshot> snapshot,
                 std::shared_ptr<world::WorldSaveHandler> saveHandler,
                 double spawnX, double spawnY, double spawnZ,
                 std::int64_t worldSeed,
                 ReturnToTitleCallback returnToTitle,
                 OpenScreenCallback openScreen);

    void init(int width, int height) override;
    void removed() override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return false; }

    // Called by MinecraftClient::render() so terrain stays visible behind the pause menu.
    void renderWorld();

private:
    void openPauseMenu();
    void maybeRechunk();

    Render::Window& window_;
    std::shared_ptr<Render::GameRenderer> gameRenderer_;
    std::shared_ptr<network::WorldSnapshot> snapshot_;
    std::shared_ptr<world::WorldSaveHandler> saveHandler_;

    // Player state
    double playerX_ = 0.0;
    double playerY_ = 64.0;
    double playerZ_ = 0.0;
    float  yaw_     = 0.0f;
    float  pitch_   = 0.0f;

    std::int64_t worldSeed_ = 0;

    ReturnToTitleCallback returnToTitle_;
    OpenScreenCallback    openScreen_;

    // Re-chunk: fire establish() on a background thread when the player walks
    // far enough from the current snapshot centre.
    std::future<std::shared_ptr<network::WorldSnapshot>> pendingSnapshot_;
    // Snapshot centre tracked to decide when to re-request
    int snapshotCentreX_ = 0;
    int snapshotCentreZ_ = 0;
    // Monotonically increasing revision so BlockRenderer always detects a new snapshot
    std::uint64_t nextRevision_ = 1;

    // How many blocks from snapshot centre before we re-request (half the
    // render-distance radius = 4*16/2 = 32 blocks)
    static constexpr int kRechunkThreshold = 32;
    static constexpr int kRenderDistance   = 4;

    // Mouse sensitivity (degrees per pixel)
    static constexpr float  kMouseSensitivity = 0.15f;
    // Movement speed (blocks per tick)
    static constexpr double kMoveSpeed = 0.2;
};

} // namespace Client::Gui
