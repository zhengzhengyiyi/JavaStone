#pragma once

#include "client/gui/Screen.h"
#include "client/gui/ChatScreen.h"
#include "network/Packets.h"
#include "network/InMemoryNetworkBridge.h"
#include "render/GameRenderer.h"

#include <atomic>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>

namespace Render { class Window; }
namespace world { class WorldSaveHandler; }

namespace client { class IntegratedClient; }
namespace server { class IntegratedServer; }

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
                 int clientViewDistance,
                 double spawnX, double spawnY, double spawnZ,
                 std::int64_t worldSeed,
                 ReturnToTitleCallback returnToTitle,
                 OpenScreenCallback openScreen);

    void init(int width, int height) override;
    void removed() override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    bool shouldCloseOnEscape() const override { return false; }
    void setClientViewDistance(int distance);

    // Called by MinecraftClient::render() so terrain stays visible behind the pause menu.
    void renderWorld();

private:
    struct LoadedChunk {
        int chunkX = 0;
        int chunkZ = 0;
        std::vector<std::uint16_t> blocks;
        std::vector<std::uint8_t> biomes;
    };

    struct ChunkLoadQueue {
        std::mutex mutex;
        std::deque<LoadedChunk> chunks;
    };

    void openPauseMenu();
    void maybeRechunk();
    void prepareSnapshot(int centerChunkX, int centerChunkZ, int radius);
    void startChunkLoad(int centerChunkX, int centerChunkZ, int radius);
    void applyLoadedChunks();
    void openChatScreen();

    Render::Window& window_;
    std::shared_ptr<Render::GameRenderer> gameRenderer_;
    std::shared_ptr<network::WorldSnapshot> snapshot_;
    std::shared_ptr<world::WorldSaveHandler> saveHandler_;

    // Network components
    std::shared_ptr<::network::InMemoryNetworkBridge> networkBridge_;
    std::shared_ptr<client::IntegratedClient> integratedClient_;
    std::shared_ptr<server::IntegratedServer> integratedServer_;

    // Player state
    double playerX_ = 0.0;
    double playerY_ = 64.0;
    double playerZ_ = 0.0;
    float  yaw_     = 0.0f;
    float  pitch_   = 0.0f;

    std::int64_t worldSeed_ = 0;
    int clientViewDistance_ = 12;
    bool viewDistanceChanged_ = false;
    int pendingSnapshotViewDistance_ = 0;
    bool initialMeshSubmitted_ = false;
    bool expandedSnapshotPrepared_ = false;
    std::vector<std::string> chatMessages_;

    ReturnToTitleCallback returnToTitle_;
    OpenScreenCallback    openScreen_;

    // Re-chunk: fire establish() on a background thread when the player walks
    // far enough from the current snapshot centre.
    std::shared_ptr<ChunkLoadQueue> chunkLoadQueue_ = std::make_shared<ChunkLoadQueue>();
    std::future<bool> pendingSnapshot_;
    int pendingCenterChunkX_ = 0;
    int pendingCenterChunkZ_ = 0;
    // Snapshot centre tracked to decide when to re-request
    int snapshotCentreX_ = 0;
    int snapshotCentreZ_ = 0;
    // Monotonically increasing revision so BlockRenderer always detects a new snapshot
    std::uint64_t nextRevision_ = 1;

    // Mouse sensitivity (degrees per pixel)
    static constexpr float  kMouseSensitivity = 0.15f;
    // Movement speed (blocks per tick)
    static constexpr double kMoveSpeed = 0.2;
};

} // namespace Client::Gui
