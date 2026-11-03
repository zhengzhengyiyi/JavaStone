#include "client/gui/InGameScreen.h"
#include "client/gui/GameMenuScreen.h"
#include "client/gui/SettingsScreen.h"
#include "client/gui/ChatScreen.h"
#include "client/gui/hud/InGameHud.h"
#include "client/IntegratedClient.h"
#include "render/Window.h"
#include "world/ChunkDistance.h"
#include "world/WorldSaveHandler.h"
#include "world/structure/StructureManager.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"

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
                           std::shared_ptr<client::IntegratedClient> integratedClient,
                           std::shared_ptr<network::WorldSnapshot> snapshot,
                           std::shared_ptr<world::WorldSaveHandler> saveHandler,
                           GameOptions& gameOptions,
                           int clientViewDistance,
                           double spawnX, double spawnY, double spawnZ,
                           float spawnYaw, float spawnPitch, std::string playerUuid,
                           std::string gameMode, std::string levelName,
                           std::int64_t worldSeed,
                           double mouseSensitivity, bool invertYMouse,
                           ReturnToTitleCallback returnToTitle,
                           OpenScreenCallback openScreen)
    : Screen("in_game")
    , window_(window)
    , gameRenderer_(std::move(gameRenderer))
    , integratedClient_(std::move(integratedClient))
    , snapshot_(std::move(snapshot))
    , clientWorld_(std::make_unique<client::ClientWorld>(snapshot_))
    , saveHandler_(std::move(saveHandler))
    , gameOptions_(gameOptions)
    , playerUuid_(std::move(playerUuid))
    , gameMode_(std::move(gameMode))
    , levelName_(std::move(levelName))
    , spawnX_(static_cast<int>(std::floor(spawnX)))
    , spawnY_(static_cast<int>(std::floor(spawnY)))
    , spawnZ_(static_cast<int>(std::floor(spawnZ)))
    , worldSeed_(worldSeed)
    , clientViewDistance_(world::ChunkDistance::clampClientViewDistance(clientViewDistance))
    , mouseSensitivity_(mouseSensitivity)
    , invertYMouse_(invertYMouse)
    , returnToTitle_(std::move(returnToTitle))
    , openScreen_(std::move(openScreen))
{
    // Initialize player inventory
    playerInventory_ = std::make_shared<inventory::PlayerInventory>();
    
    // Initialize HUD
    inGameHud_ = std::make_unique<Client::Gui::Hud::InGameHud>(playerInventory_);

    player_.setPosition(spawnX, spawnY, spawnZ, spawnYaw, spawnPitch);
    player_.initializeMovementTracking();
    integratedClient_->setPlayerPositionCallback([this](double x, double y, double z, float yaw, float pitch) {
        player_.setPositionFromServer(x, y, z, yaw, pitch);
    });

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
    integratedClient_->getNetworkHandler()->setBlockUpdateCallback([this](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        chunkLoadQueue_->blockUpdates.push_back({packet.blockX, packet.blockY, packet.blockZ,
                                                  static_cast<std::uint16_t>(packet.blockState)});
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
    if (saveHandler_) {
        if (snapshot_) saveHandler_->saveChunks(*snapshot_);
        world::SavedPlayerPosition position;
        position.x = player_.getX();
        position.y = player_.getY();
        position.z = player_.getZ();
        position.yaw = player_.getYaw();
        position.pitch = player_.getPitch();
        position.onGround = player_.isOnGround();
        saveHandler_->savePlayerData(playerUuid_, position);
        saveHandler_->saveWorld(worldSeed_, gameMode_, levelName_, spawnX_, spawnY_, spawnZ_,
                    playerUuid_, &position);
    }
}

void InGameScreen::setClientViewDistance(int distance) {
    const int clampedDistance = world::ChunkDistance::clampClientViewDistance(distance);
    if (clientViewDistance_ == clampedDistance) return;
    clientViewDistance_ = clampedDistance;
    viewDistanceChanged_ = true;
}

void InGameScreen::tick() {
    double mouseDeltaX = 0.0;
    double mouseDeltaY = 0.0;
    window_.getMouseDelta(mouseDeltaX, mouseDeltaY);
    player_.look(mouseDeltaX, mouseDeltaY, mouseSensitivity_, invertYMouse_);
    player_.setInput(window_.isKeyDown(GLFW_KEY_W), window_.isKeyDown(GLFW_KEY_S),
                     window_.isKeyDown(GLFW_KEY_A), window_.isKeyDown(GLFW_KEY_D),
                     window_.isKeyDown(GLFW_KEY_SPACE), window_.isKeyDown(GLFW_KEY_LEFT_CONTROL));
    player_.tickMovement(*clientWorld_);
    player_.sendMovementPackets(*integratedClient_);
    applyBlockUpdates();

    // Tick HUD
    if (inGameHud_) {
        inGameHud_->tick();
    }

    if (viewDistanceChanged_) {
        pendingSnapshotViewDistance_ = clientViewDistance_;
        maybeRechunk();
        viewDistanceChanged_ = false;
    }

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
        const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
        const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
        prepareSnapshot(centerChunkX, centerChunkZ, radius);
        expandedSnapshotPrepared_ = true;
        viewDistanceChanged_ = true;
    }

    if (expandedSnapshotPrepared_ && (!gameRenderer_ || !gameRenderer_->isMeshPending())) {
        applyLoadedChunks();
        unloadChunksOutsideViewDistance();
    }
    if (pendingSnapshot_.valid() || !expandedSnapshotPrepared_) return;

    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        if (!chunkLoadQueue_->chunks.empty()) return;
    }

    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    const int dx = centerChunkX - pendingCenterChunkX_;
    const int dz = centerChunkZ - pendingCenterChunkZ_;
    const int recenterThreshold = std::max(1, watchDistance / 2);
    const bool shouldRecenter = std::abs(dx) >= recenterThreshold || std::abs(dz) >= recenterThreshold;
    const bool dimensionsChanged = snapshot_->width != (watchDistance * 2 + 1) * 16;
    if (!viewDistanceChanged_ && !shouldRecenter && !dimensionsChanged) return;
    if (gameRenderer_ && gameRenderer_->isMeshPending()) return;

    prepareSnapshot(centerChunkX, centerChunkZ, watchDistance);
    // Request chunks from server instead of generating locally (async)
    integratedClient_->requestChunksAroundPlayer(player_.getX(), player_.getZ(), watchDistance);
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
    clientWorld_->setSnapshot(snapshot_);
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
        markChunkAndAdjacentChunksDirty(chunk.chunkX, chunk.chunkZ);
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::applyBlockUpdates() {
    if (!snapshot_) return;
    std::deque<ChunkLoadQueue::BlockUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->blockUpdates);
    }
    bool changed = false;
    for (const auto& update : updates) {
        const int localX = update.x - snapshot_->originX;
        const int localZ = update.z - snapshot_->originZ;
        if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
            update.y < snapshot_->minY || update.y >= snapshot_->minY + snapshot_->height) continue;
        const std::size_t index = (static_cast<std::size_t>(update.y - snapshot_->minY) * snapshot_->depth + localZ) *
                                  snapshot_->width + localX;
        if (snapshot_->blocks[index] == update.state) continue;
        snapshot_->blocks[index] = update.state;
        markBlockAndAdjacentChunksDirty(update.x, update.z);
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::unloadChunksOutsideViewDistance() {
    if (!snapshot_ || snapshot_->loadedChunks.empty()) return;

    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);

    bool changed = false;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;

    for (int chunkZ = 0; chunkZ < rows; ++chunkZ) {
        for (int chunkX = 0; chunkX < columns; ++chunkX) {
            const std::size_t chunkIndex = static_cast<std::size_t>(chunkZ) * columns + chunkX;
            if (!snapshot_->loadedChunks[chunkIndex]) continue;

            const int worldChunkX = snapshot_->originX / 16 + chunkX;
            const int worldChunkZ = snapshot_->originZ / 16 + chunkZ;

            const int dx = worldChunkX - centerChunkX;
            const int dz = worldChunkZ - centerChunkZ;

            // Unload chunk if outside circular view distance
            if (!world::ChunkDistance::isWithinCircularViewDistance(dx, dz, watchDistance)) {
                // Clear chunk data (set to air/blocks=0)
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            const std::size_t index = (static_cast<std::size_t>(y) * snapshot_->depth + chunkZ * 16 + z) *
                                                     snapshot_->width + chunkX * 16 + x;
                            snapshot_->blocks[index] = 0; // Air block
                        }
                    }
                }
                snapshot_->loadedChunks[chunkIndex] = 0;
                markChunkAndAdjacentChunksDirty(worldChunkX, worldChunkZ);
                changed = true;
            }
        }
    }

    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::renderWorld() {
    if (gameRenderer_ && snapshot_) {
        // Calculate camera position based on perspective
        double camX = player_.getX();
        double camY = player_.getY();
        double camZ = player_.getZ();
        float camYaw = player_.getYaw();
        float camPitch = player_.getPitch();
        const auto target = raycastBlock(3.0);

        if (cameraPerspective_ != 0) {
            const double thirdPersonDistance = 4.0;
            if (cameraPerspective_ == 2) {
                camYaw += 180.0f;
                camPitch = -camPitch;
            }

            const double yawRadians = camYaw * (M_PI / 180.0);
            const double pitchRadians = camPitch * (M_PI / 180.0);
            const double horizontalScale = std::cos(pitchRadians);
            const double forwardX = -std::sin(yawRadians) * horizontalScale;
            const double forwardY = -std::sin(pitchRadians);
            const double forwardZ = std::cos(yawRadians) * horizontalScale;
            camX -= forwardX * thirdPersonDistance;
            camY -= forwardY * thirdPersonDistance;
            camZ -= forwardZ * thirdPersonDistance;
        }

        gameRenderer_->render(snapshot_, width_, height_,
                      camX, camY, camZ, camYaw, camPitch,
                      static_cast<float>(gameOptions_.fov),
                      player_.getStandingEyeHeight(),
                      player_.getX(), player_.getY(), player_.getZ(), player_.getYaw(),
                      player_.getLimbAngle(), player_.getLimbDistance(), cameraPerspective_ != 0,
                      target.has_value(), target ? target->pos.getX() : 0,
                      target ? target->pos.getY() : 0, target ? target->pos.getZ() : 0);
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

    // Render hotbar and HUD
    if (inGameHud_) {
        inGameHud_->render(context, width_, height_);
    }

    if (context.text) {
        const std::string pos =
            "XYZ: " +
            std::to_string(static_cast<int>(player_.getX())) + " / " +
            std::to_string(static_cast<int>(player_.getY())) + " / " +
            std::to_string(static_cast<int>(player_.getZ()));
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
    if (key == GLFW_KEY_F5) {
        // Cycle camera perspective: 0=first, 1=third-back, 2=third-front
        cameraPerspective_ = (cameraPerspective_ + 1) % 3;
        return true;
    }
    // Hotbar slot selection (1-9 keys)
    if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        int slot = key - GLFW_KEY_1;
        if (playerInventory_) {
            playerInventory_->setSelectedSlot(slot);
            auto packet = std::make_shared<network::packet::c2s::play::UpdateSelectedSlotC2SPacket>();
            packet->selectedSlot = slot;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        }
        return true;
    }
    return false;
}

bool InGameScreen::mouseClicked(double mouseX, double mouseY, int button) {
    // Button 0 = left click (break block)
    // Button 1 = right click (place block)
    if (button == 0) {
        const auto hit = raycastBlock(3.0);
        if (hit) {
            for (const auto action : {network::packet::c2s::play::PlayerActionC2SPacket::Action::START_DESTROY_BLOCK,
                                      network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK}) {
                auto packet = std::make_shared<network::packet::c2s::play::PlayerActionC2SPacket>();
                packet->action = action;
                packet->blockX = hit->pos.getX();
                packet->blockY = hit->pos.getY();
                packet->blockZ = hit->pos.getZ();
                packet->direction = static_cast<int>(hit->side);
                integratedClient_->getNetworkHandler()->sendPacket(packet);
            }
        }
        return true;
    } else if (button == 1) {
        const auto hit = raycastBlock(3.0);
        if (snapshot_ && hit && playerInventory_) {
            const Math::BlockPos target = hit->pos.offset(hit->side);
            const int localX = target.getX() - snapshot_->originX;
            const int localZ = target.getZ() - snapshot_->originZ;
            const bool insideSnapshot = localX >= 0 && localZ >= 0 && localX < snapshot_->width &&
                localZ < snapshot_->depth && target.getY() >= snapshot_->minY &&
                target.getY() < snapshot_->minY + snapshot_->height;
            const int selectedSlot = playerInventory_->getSelectedSlot();
            inventory::ItemStack stack = playerInventory_->getStack(selectedSlot);
            if (insideSnapshot && !stack.isEmpty() && snapshot_->getBlock(localX, target.getY(), localZ) == 0) {
                auto packet = std::make_shared<network::packet::c2s::play::PlayerInteractBlockC2CPacket>();
                packet->blockX = hit->pos.getX();
                packet->blockY = hit->pos.getY();
                packet->blockZ = hit->pos.getZ();
                packet->face = static_cast<int>(hit->side);
                packet->hitX = hit->hitX;
                packet->hitY = hit->hitY;
                packet->hitZ = hit->hitZ;
                integratedClient_->getNetworkHandler()->sendPacket(packet);
                if (stack.count > 1) {
                    --stack.count;
                } else {
                    stack = inventory::ItemStack();
                }
                playerInventory_->setStack(selectedSlot, stack);
            }
        }
        return true;
    }
    return false;
}

std::optional<InGameScreen::BlockRaycastHit> InGameScreen::raycastBlock(double maxDistance) const {
    if (!snapshot_ || maxDistance < 0.0) return std::nullopt;

    const Math::Box playerBounds = player_.getBoundingBox();
    const double startX = (playerBounds.x1 + playerBounds.x2) * 0.5 + blockRayOffset_.x;
    const double startY = playerBounds.y1 + player_.getStandingEyeHeight() + blockRayOffset_.y;
    const double startZ = (playerBounds.z1 + playerBounds.z2) * 0.5 + blockRayOffset_.z;

    // Convert yaw/pitch to direction vector
    float yawRad = player_.getYaw() * (M_PI / 180.0);
    float pitchRad = player_.getPitch() * (M_PI / 180.0);

    double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    double dirY = -std::sin(pitchRad);
    double dirZ = std::cos(yawRad) * std::cos(pitchRad);

    double length = std::sqrt(dirX * dirX + dirY * dirY + dirZ * dirZ);
    if (length == 0.0) return std::nullopt;
    dirX /= length;
    dirY /= length;
    dirZ /= length;

    int blockX = static_cast<int>(std::floor(startX));
    int blockY = static_cast<int>(std::floor(startY));
    int blockZ = static_cast<int>(std::floor(startZ));
    const int stepX = (dirX > 0.0) - (dirX < 0.0);
    const int stepY = (dirY > 0.0) - (dirY < 0.0);
    const int stepZ = (dirZ > 0.0) - (dirZ < 0.0);
    const double deltaX = stepX == 0 ? INFINITY : std::abs(1.0 / dirX);
    const double deltaY = stepY == 0 ? INFINITY : std::abs(1.0 / dirY);
    const double deltaZ = stepZ == 0 ? INFINITY : std::abs(1.0 / dirZ);
    double nextX = stepX > 0 ? (blockX + 1.0 - startX) * deltaX :
                   stepX < 0 ? (startX - blockX) * deltaX : INFINITY;
    double nextY = stepY > 0 ? (blockY + 1.0 - startY) * deltaY :
                   stepY < 0 ? (startY - blockY) * deltaY : INFINITY;
    double nextZ = stepZ > 0 ? (blockZ + 1.0 - startZ) * deltaZ :
                   stepZ < 0 ? (startZ - blockZ) * deltaZ : INFINITY;

    double distance = 0.0;
    Math::Direction enteredSide = Math::Direction::DOWN;
    while (distance <= maxDistance) {
        const int localX = blockX - snapshot_->originX;
        const int localZ = blockZ - snapshot_->originZ;
        if (snapshot_->getBlock(localX, blockY, localZ) != 0) {
            const float hitX = static_cast<float>(std::clamp(startX + dirX * distance - blockX, 0.0, 1.0));
            const float hitY = static_cast<float>(std::clamp(startY + dirY * distance - blockY, 0.0, 1.0));
            const float hitZ = static_cast<float>(std::clamp(startZ + dirZ * distance - blockZ, 0.0, 1.0));
            return BlockRaycastHit{Math::BlockPos(blockX, blockY, blockZ), enteredSide, hitX, hitY, hitZ};
        }

        if (nextX <= nextY && nextX <= nextZ) {
            distance = nextX;
            if (distance > maxDistance) break;
            blockX += stepX;
            nextX += deltaX;
            enteredSide = stepX > 0 ? Math::Direction::WEST : Math::Direction::EAST;
        } else if (nextY <= nextZ) {
            distance = nextY;
            if (distance > maxDistance) break;
            blockY += stepY;
            nextY += deltaY;
            enteredSide = stepY > 0 ? Math::Direction::DOWN : Math::Direction::UP;
        } else {
            distance = nextZ;
            if (distance > maxDistance) break;
            blockZ += stepZ;
            nextZ += deltaZ;
            enteredSide = stepZ > 0 ? Math::Direction::NORTH : Math::Direction::SOUTH;
        }
    }
    return std::nullopt;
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

void InGameScreen::markBlockAndAdjacentChunksDirty(int worldX, int worldZ) {
    const int chunkX = static_cast<int>(std::floor(worldX / 16.0));
    const int chunkZ = static_cast<int>(std::floor(worldZ / 16.0));
    const int localX = worldX - chunkX * 16;
    const int localZ = worldZ - chunkZ * 16;
    const int minOffsetX = localX == 0 ? -1 : 0;
    const int maxOffsetX = localX == 15 ? 1 : 0;
    const int minOffsetZ = localZ == 0 ? -1 : 0;
    const int maxOffsetZ = localZ == 15 ? 1 : 0;
    for (int offsetZ = minOffsetZ; offsetZ <= maxOffsetZ; ++offsetZ) {
        for (int offsetX = minOffsetX; offsetX <= maxOffsetX; ++offsetX) {
            if (gameRenderer_) gameRenderer_->markChunkDirty(chunkX + offsetX, chunkZ + offsetZ);
        }
    }
}

void InGameScreen::markChunkAndAdjacentChunksDirty(int chunkX, int chunkZ) {
    if (!gameRenderer_) return;
    for (int offsetZ = -1; offsetZ <= 1; ++offsetZ) {
        for (int offsetX = -1; offsetX <= 1; ++offsetX) {
            gameRenderer_->markChunkDirty(chunkX + offsetX, chunkZ + offsetZ);
        }
    }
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
        /* options */       [this, self]() {
            auto settings = std::make_shared<SettingsScreen>(
                gameOptions_,
                [this, self]() { openPauseMenu(); },  // Return to pause menu
                [this](std::shared_ptr<Screen> s) { openScreen_(s); },
                nullptr,
                [this](bool enabled) { window_.setVSync(enabled); });
            openScreen_(settings);
        },
        /* returnToTitle */ [this]() {
            if (saveHandler_ && snapshot_) saveHandler_->saveChunks(*snapshot_);
            if (returnToTitle_) returnToTitle_();
        }
    );
    openScreen_(menu);
}

} // namespace Client::Gui
