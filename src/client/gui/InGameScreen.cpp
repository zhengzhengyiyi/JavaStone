#include "client/gui/InGameScreen.h"
#include "client/gui/GameMenuScreen.h"
#include "client/gui/ChatScreen.h"
#include "client/IntegratedClient.h"
#include "server/IntegratedServer.h"
#include "render/Window.h"
#include "world/ChunkDistance.h"
#include "world/ChunkSerializer.h"
#include "world/WorldSaveHandler.h"
#include "world/gen/BiomeRegistry.h"
#include "world/structure/StructureManager.h"
#include "network/PacketRegistry.h"
#include "network/PacketByteBuf.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <iostream>
#include <sstream>
#include <set>
#include <sstream>
#include <string>

namespace Client::Gui {

InGameScreen::InGameScreen(Render::Window& window,
                           std::shared_ptr<Render::GameRenderer> gameRenderer,
                           std::shared_ptr<network::WorldSnapshot> snapshot,
                           std::shared_ptr<world::WorldSaveHandler> saveHandler,
                           int clientViewDistance,
                           double spawnX, double spawnY, double spawnZ,
                           std::int64_t worldSeed,
                           ReturnToTitleCallback returnToTitle,
                           OpenScreenCallback openScreen)
    : Screen("in_game")
    , window_(window)
    , gameRenderer_(std::move(gameRenderer))
    , snapshot_(std::move(snapshot))
    , saveHandler_(std::move(saveHandler))
    , playerX_(spawnX)
    , playerY_(spawnY)
    , playerZ_(spawnZ)
    , worldSeed_(worldSeed)
    , clientViewDistance_(world::ChunkDistance::clampClientViewDistance(clientViewDistance))
    , returnToTitle_(std::move(returnToTitle))
    , openScreen_(std::move(openScreen))
{
    // Initialize packet registry
    network::initializePacketRegistry();

    // Create network components
    networkBridge_ = std::make_shared<network::InMemoryNetworkBridge>();
    integratedClient_ = std::make_shared<client::IntegratedClient>();
    integratedServer_ = std::make_shared<server::IntegratedServer>();

    // Initialize server with world data
    auto biomeLookup = [this](int worldX, int worldZ) -> const world::gen::BiomeDefinition& {
        const std::vector<std::uint8_t> biome =
            world::ChunkSerializer::generateBiomeMap(worldSeed_, worldX, worldZ, 1, 1);
        return world::gen::BiomeRegistry::fromRawId(biome.front());
    };
    integratedServer_->initialize(worldSeed_, biomeLookup);

    // Connect client and server via bridge
    integratedClient_->connectToNetwork(*networkBridge_);
    integratedServer_->connectToNetwork(*networkBridge_);

    // Set up chat message callback
    integratedClient_->setChatMessageCallback([this](const std::string& message) {
        chatMessages_.push_back(message);
        if (chatMessages_.size() > 10) {
            chatMessages_.erase(chatMessages_.begin());
        }
    });

    // Set up chunk data callback - receive chunks from server
    integratedClient_->setChunkDataCallback([this](int chunkX, int chunkZ,
                                                   const std::vector<std::uint16_t>& blocks,
                                                   const std::vector<std::uint8_t>& biomes) {
        LoadedChunk chunk;
        chunk.chunkX = chunkX;
        chunk.chunkZ = chunkZ;
        chunk.blocks = blocks;
        chunk.biomes = biomes;

        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        chunkLoadQueue_->chunks.push_back(std::move(chunk));
    });

    if (snapshot_) {
        snapshot_->revision = nextRevision_++;
        snapshotCentreX_ = snapshot_->originX + snapshot_->width / 2;
        snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth / 2;
        viewDistanceChanged_ = true;
    }
}

void InGameScreen::init(int width, int height) {
    Screen::init(width, height);
    window_.setCursorLocked(true);
    std::cout << "InGameScreen: entered world (seed=" << worldSeed_ << ")" << std::endl;
}

void InGameScreen::removed() {
    window_.setCursorLocked(false);
}

void InGameScreen::setClientViewDistance(int distance) {
    const int clampedDistance = world::ChunkDistance::clampClientViewDistance(distance);
    if (clientViewDistance_ == clampedDistance) return;
    clientViewDistance_ = clampedDistance;
    viewDistanceChanged_ = true;
}

void InGameScreen::tick() {
    // Update server with player position
    integratedServer_->updatePlayerPosition(playerX_, playerZ_);

    if (viewDistanceChanged_) {
        pendingSnapshotViewDistance_ = clientViewDistance_;
        maybeRechunk();
        viewDistanceChanged_ = false;
    }

    double dx = 0.0, dy = 0.0;
    window_.getMouseDelta(dx, dy);
    yaw_ += static_cast<float>(dx) * kMouseSensitivity;
    pitch_ += static_cast<float>(dy) * kMouseSensitivity;
    pitch_ = std::clamp(pitch_, -89.9f, 89.9f);

    const double radYaw = yaw_ * (M_PI / 180.0);
    const double fwdX = -std::sin(radYaw);
    const double fwdZ = std::cos(radYaw);
    const double rightX = -std::cos(radYaw);
    const double rightZ = std::sin(radYaw);

    double moveX = 0.0, moveZ = 0.0, moveY = 0.0;
    if (window_.isKeyDown(GLFW_KEY_W)) { moveX += fwdX; moveZ += fwdZ; }
    if (window_.isKeyDown(GLFW_KEY_S)) { moveX -= fwdX; moveZ -= fwdZ; }
    if (window_.isKeyDown(GLFW_KEY_A)) { moveX -= rightX; moveZ -= rightZ; }
    if (window_.isKeyDown(GLFW_KEY_D)) { moveX += rightX; moveZ += rightZ; }
    if (window_.isKeyDown(GLFW_KEY_SPACE)) moveY += 1.0;
    if (window_.isKeyDown(GLFW_KEY_LEFT_SHIFT)) moveY -= 1.0;

    const double horizontalLength = std::sqrt(moveX * moveX + moveZ * moveZ);
    if (horizontalLength > 1.0) {
        moveX /= horizontalLength;
        moveZ /= horizontalLength;
    }
    playerX_ += moveX * kMoveSpeed;
    playerY_ += moveY * kMoveSpeed;
    playerZ_ += moveZ * kMoveSpeed;
    maybeRechunk();
}

void InGameScreen::maybeRechunk() {
    if (pendingSnapshot_.valid() &&
        pendingSnapshot_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        if (!pendingSnapshot_.get()) {
            std::cerr << "Chunk loading failed" << std::endl;
            viewDistanceChanged_ = true;
        } else if (pendingSnapshotViewDistance_ != clientViewDistance_) {
            viewDistanceChanged_ = true;
        }
    }

    if (initialMeshSubmitted_ && !expandedSnapshotPrepared_ &&
        (!gameRenderer_ || !gameRenderer_->isMeshPending())) {
        const int radius = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
        const int centerChunkX = static_cast<int>(std::floor(playerX_ / 16.0));
        const int centerChunkZ = static_cast<int>(std::floor(playerZ_ / 16.0));
        prepareSnapshot(centerChunkX, centerChunkZ, radius);
        expandedSnapshotPrepared_ = true;
        viewDistanceChanged_ = true;
    }

    if (expandedSnapshotPrepared_ && (!gameRenderer_ || !gameRenderer_->isMeshPending())) {
        applyLoadedChunks();
    }
    if (pendingSnapshot_.valid() || !expandedSnapshotPrepared_) return;

    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        if (!chunkLoadQueue_->chunks.empty()) return;
    }

    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
    const int centerChunkX = static_cast<int>(std::floor(playerX_ / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(playerZ_ / 16.0));
    const int dx = centerChunkX - pendingCenterChunkX_;
    const int dz = centerChunkZ - pendingCenterChunkZ_;
    const int recenterThreshold = std::max(1, watchDistance / 2);
    const bool shouldRecenter = std::abs(dx) >= recenterThreshold || std::abs(dz) >= recenterThreshold;
    const bool dimensionsChanged = snapshot_->width != (watchDistance * 2 + 1) * 16;
    if (!viewDistanceChanged_ && !shouldRecenter && !dimensionsChanged) return;
    if (gameRenderer_ && gameRenderer_->isMeshPending()) return;

    prepareSnapshot(centerChunkX, centerChunkZ, watchDistance);
    // Request chunks from server instead of generating locally (async)
    integratedServer_->requestChunksAroundPlayer(playerX_, playerZ_, watchDistance);
}

void InGameScreen::prepareSnapshot(int centerChunkX, int centerChunkZ, int radius) {
    auto expanded = std::make_shared<network::WorldSnapshot>();
    expanded->originX = (centerChunkX - radius) * 16;
    expanded->originZ = (centerChunkZ - radius) * 16;
    expanded->minY = 0;
    expanded->width = (radius * 2 + 1) * 16;
    expanded->depth = (radius * 2 + 1) * 16;
    expanded->height = 256;
    expanded->blocks.resize(static_cast<std::size_t>(expanded->width) * expanded->depth * expanded->height);
    expanded->biomes.resize(static_cast<std::size_t>(expanded->width) * expanded->depth);
    expanded->loadedChunks.assign(static_cast<std::size_t>(expanded->width / 16) * (expanded->depth / 16), 0);

    if (snapshot_ && !snapshot_->loadedChunks.empty()) {
        for (int oldChunkZ = 0; oldChunkZ < snapshot_->depth / 16; ++oldChunkZ) {
            for (int oldChunkX = 0; oldChunkX < snapshot_->width / 16; ++oldChunkX) {
                const std::size_t oldChunkIndex = static_cast<std::size_t>(oldChunkZ) * (snapshot_->width / 16) + oldChunkX;
                if (!snapshot_->loadedChunks[oldChunkIndex]) continue;
                const int worldChunkX = snapshot_->originX / 16 + oldChunkX;
                const int worldChunkZ = snapshot_->originZ / 16 + oldChunkZ;
                const int distanceX = worldChunkX - centerChunkX;
                const int distanceZ = worldChunkZ - centerChunkZ;
                if (!world::ChunkDistance::isWithinCircularViewDistance(distanceX, distanceZ, radius)) continue;
                const int newChunkX = worldChunkX - expanded->originX / 16;
                const int newChunkZ = worldChunkZ - expanded->originZ / 16;
                if (newChunkX < 0 || newChunkX >= expanded->width / 16 ||
                    newChunkZ < 0 || newChunkZ >= expanded->depth / 16) continue;
                const std::size_t newChunkIndex = static_cast<std::size_t>(newChunkZ) *
                    (expanded->width / 16) + newChunkX;
                expanded->loadedChunks[newChunkIndex] = 1;
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            expanded->blocks[(static_cast<std::size_t>(y) * expanded->depth + newChunkZ * 16 + z) *
                                                 expanded->width + newChunkX * 16 + x] =
                                snapshot_->getBlock(oldChunkX * 16 + x, y, oldChunkZ * 16 + z);
                        }
                    }
                }
                for (int z = 0; z < 16; ++z) {
                    for (int x = 0; x < 16; ++x) {
                        expanded->biomes[static_cast<std::size_t>(newChunkZ * 16 + z) * expanded->width +
                                         newChunkX * 16 + x] = snapshot_->biomes[
                            static_cast<std::size_t>(oldChunkZ * 16 + z) * snapshot_->width + oldChunkX * 16 + x];
                    }
                }
            }
        }
    }
    expanded->revision = nextRevision_++;
    snapshot_ = std::move(expanded);
    snapshotCentreX_ = centerChunkX * 16;
    snapshotCentreZ_ = centerChunkZ * 16;
    pendingCenterChunkX_ = centerChunkX;
    pendingCenterChunkZ_ = centerChunkZ;
}

void InGameScreen::startChunkLoad(int centerChunkX, int centerChunkZ, int radius) {
    // Chunks are now sent from server via network packets
    // This old client-side generation is no longer used
    // pendingSnapshot_ = std::async(std::launch::async, ...);
    pendingSnapshot_ = std::async(std::launch::async, []() { return true; });
}

void InGameScreen::applyLoadedChunks() {
    bool changed = false;
    for (int count = 0; count < 1; ++count) {
        LoadedChunk chunk;
        {
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            if (chunkLoadQueue_->chunks.empty()) break;
            chunk = std::move(chunkLoadQueue_->chunks.front());
            chunkLoadQueue_->chunks.pop_front();
        }
        const int localX = chunk.chunkX * 16 - snapshot_->originX;
        const int localZ = chunk.chunkZ * 16 - snapshot_->originZ;
        if (localX < 0 || localZ < 0 || localX + 16 > snapshot_->width || localZ + 16 > snapshot_->depth ||
            chunk.blocks.size() != 16 * 16 * 256) continue;
        for (int y = 0; y < 256; ++y) {
            for (int z = 0; z < 16; ++z) {
                const std::size_t destination =
                    (static_cast<std::size_t>(y) * snapshot_->depth + localZ + z) * snapshot_->width + localX;
                const std::size_t source = (static_cast<std::size_t>(y) * 16 + z) * 16;
                std::copy_n(chunk.blocks.begin() + source, 16, snapshot_->blocks.begin() + destination);
            }
        }
        if (chunk.biomes.size() == 256) {
            for (int z = 0; z < 16; ++z) {
                std::copy_n(chunk.biomes.begin() + z * 16, 16,
                            snapshot_->biomes.begin() + static_cast<std::size_t>(localZ + z) * snapshot_->width + localX);
            }
        }
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * (snapshot_->width / 16) + localX / 16;
        snapshot_->loadedChunks[chunkIndex] = 1;
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::renderWorld() {
    if (gameRenderer_ && snapshot_) {
        gameRenderer_->render(snapshot_, width_, height_,
                              playerX_, playerY_, playerZ_,
                              yaw_, pitch_);
        initialMeshSubmitted_ = true;
    }
}

void InGameScreen::render(const DrawContext& context, double /*mouseX*/, double /*mouseY*/) {
    // Render the 3-D world
    renderWorld();

    // --- HUD ---
    if (context.fill) {
        const int cx = width_  / 2;
        const int cy = height_ / 2;
        // Crosshair
        context.fill(cx - 5, cy - 1, 10, 2, 0xffffffff);
        context.fill(cx - 1, cy - 5,  2, 10, 0xffffffff);
    }

    if (context.text) {
        const std::string pos =
            "XYZ: " +
            std::to_string(static_cast<int>(playerX_)) + " / " +
            std::to_string(static_cast<int>(playerY_)) + " / " +
            std::to_string(static_cast<int>(playerZ_));
        context.text(pos, 4, 4, 0xffffffff, false, 1);
        context.text("WASD: move  Space/Shift: up/down  T: chat  Esc: menu",
                     4, height_ - 12, 0xffaaaa00, false, 1);
    }

    // Display chat messages
    int chatY = height_ - 40;
    for (const auto& msg : chatMessages_) {
        if (context.text) context.text(msg, 4, chatY, 0xffffffff, false, 1);
        chatY -= 12;
    }
}

bool InGameScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ESCAPE) {
        openPauseMenu();
        return true;
    }
    if (key == GLFW_KEY_T || key == GLFW_KEY_SLASH) {
        openChatScreen();
        return true;
    }
    return false;
}

bool InGameScreen::charTyped(char character) {
    return false;
}

void InGameScreen::openChatScreen() {
    window_.setCursorLocked(false);
    auto chatScreen = std::make_shared<ChatScreen>(
        integratedClient_->getNetworkHandler(),
        [this]() {
            window_.setCursorLocked(true);
        }
    );
    openScreen_(chatScreen);
}

void InGameScreen::openPauseMenu() {
    if (!openScreen_) return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    auto menu = std::make_shared<GameMenuScreen>(
        /* resume */        [this, self]() {
            // Re-push InGameScreen so the main loop renders it again;
            // init() re-locks the cursor.
            openScreen_(self);
        },
        /* options */       []() { /* TODO */ },
        /* returnToTitle */ [this]() {
            if (saveHandler_ && snapshot_) saveHandler_->saveChunks(*snapshot_);
            if (returnToTitle_) returnToTitle_();
        }
    );
    openScreen_(menu);
}

} // namespace Client::Gui
