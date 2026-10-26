#include "client/gui/InGameScreen.h"
#include "client/gui/GameMenuScreen.h"
#include "render/Window.h"
#include "world/ChunkDistance.h"
#include "world/WorldSaveHandler.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <iostream>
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
    if (snapshot_) {
        snapshot_->revision = nextRevision_++;
        snapshotCentreX_ = snapshot_->originX + snapshot_->width / 2;
        snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth / 2;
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
        auto newSnapshot = pendingSnapshot_.get();
        if (newSnapshot && newSnapshot->isValid()) {
            snapshot_ = std::move(newSnapshot);
            snapshotCentreX_ = snapshot_->originX + snapshot_->width / 2;
            snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth / 2;
            viewDistanceChanged_ = false;
        }
    }
    if (pendingSnapshot_.valid()) return;
    if (gameRenderer_ && gameRenderer_->isMeshPending()) return;

    const int dx = static_cast<int>(playerX_) - snapshotCentreX_;
    const int dz = static_cast<int>(playerZ_) - snapshotCentreZ_;
    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
    const int rechunkThreshold = std::max(16, watchDistance * 8);
    if (!viewDistanceChanged_ && std::abs(dx) < rechunkThreshold && std::abs(dz) < rechunkThreshold) return;

    const std::int64_t seed = worldSeed_;
    const double playerX = playerX_;
    const double playerZ = playerZ_;
    const auto saveHandler = saveHandler_;
    pendingSnapshot_ = std::async(std::launch::async,
        [seed, playerX, playerZ, watchDistance, saveHandler, revision = nextRevision_++]() {
            auto snapshot = std::make_shared<network::WorldSnapshot>();
            const int chunkX = static_cast<int>(std::floor(playerX / 16.0));
            const int chunkZ = static_cast<int>(std::floor(playerZ / 16.0));
            snapshot->originX = (chunkX - watchDistance) * 16;
            snapshot->originZ = (chunkZ - watchDistance) * 16;
            snapshot->minY = 0;
            snapshot->width = (watchDistance * 2 + 1) * 16;
            snapshot->depth = (watchDistance * 2 + 1) * 16;
            snapshot->height = 256;
            snapshot->blocks.resize(static_cast<std::size_t>(snapshot->width) * snapshot->depth * snapshot->height);
            snapshot->biomes.resize(static_cast<std::size_t>(snapshot->width) * snapshot->depth);
            if (!saveHandler || !saveHandler->loadOrGenerateChunks(*snapshot, seed)) {
                std::cerr << "Re-chunk failed: could not load or save chunk data" << std::endl;
                return std::shared_ptr<network::WorldSnapshot>{};
            }
            snapshot->revision = revision;
            return snapshot;
        });
}

void InGameScreen::renderWorld() {
    if (gameRenderer_ && snapshot_) {
        gameRenderer_->render(snapshot_, width_, height_,
                              playerX_, playerY_, playerZ_,
                              yaw_, pitch_);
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
        context.text("WASD: move  Space/Shift: up/down  Esc: menu",
                     4, height_ - 12, 0xffaaaa00, false, 1);
    }
}

bool InGameScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ESCAPE) {
        openPauseMenu();
        return true;
    }
    return false;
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
