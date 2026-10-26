#include "client/gui/InGameScreen.h"
#include "client/gui/GameMenuScreen.h"
#include "render/Window.h"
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
    , returnToTitle_(std::move(returnToTitle))
    , openScreen_(std::move(openScreen))
{
    if (snapshot_) {
        // Give the initial snapshot a non-zero revision so re-chunks always differ
        snapshot_->revision = nextRevision_++;
        snapshotCentreX_ = snapshot_->originX + snapshot_->width  / 2;
        snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth  / 2;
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

void InGameScreen::tick() {
    // --- Mouse look ---
    double dx = 0.0, dy = 0.0;
    window_.getMouseDelta(dx, dy);
    yaw_   += static_cast<float>(dx) * kMouseSensitivity;
    pitch_ += static_cast<float>(dy) * kMouseSensitivity;
    pitch_ = std::clamp(pitch_, -89.9f, 89.9f);

    // --- WASD movement ---
    // The renderer's camera forward vector is { -sin(yaw), 0, cos(yaw) }
    // (matching Java Camera.updateRotation: horizontalPlane.x = cos(yaw+90) = -sin(yaw)).
    // Movement vectors must match exactly so W always moves toward the look direction.
    const double radYaw  = yaw_ * (M_PI / 180.0);
    const double fwdX    = -std::sin(radYaw);   // matches renderer forward X
    const double fwdZ    =  std::cos(radYaw);   // matches renderer forward Z
    // Right = cross(forward, up) — for a right-handed system with up=(0,1,0):
    //   side = cross((-sin,0,cos), (0,1,0)) = (-cos, 0, sin)
    const double rightX  = -std::cos(radYaw);
    const double rightZ  =  std::sin(radYaw);

    double moveX = 0.0, moveZ = 0.0, moveY = 0.0;
    if (window_.isKeyDown(GLFW_KEY_W))          { moveX += fwdX;   moveZ += fwdZ;   }
    if (window_.isKeyDown(GLFW_KEY_S))          { moveX -= fwdX;   moveZ -= fwdZ;   }
    if (window_.isKeyDown(GLFW_KEY_A))          { moveX -= rightX; moveZ -= rightZ; }
    if (window_.isKeyDown(GLFW_KEY_D))          { moveX += rightX; moveZ += rightZ; }
    if (window_.isKeyDown(GLFW_KEY_SPACE))      { moveY += 1.0; }
    if (window_.isKeyDown(GLFW_KEY_LEFT_SHIFT)) { moveY -= 1.0; }

    // Normalise horizontal component if moving diagonally
    const double horizLen = std::sqrt(moveX * moveX + moveZ * moveZ);
    if (horizLen > 1.0) { moveX /= horizLen; moveZ /= horizLen; }

    playerX_ += moveX * kMoveSpeed;
    playerY_ += moveY * kMoveSpeed;
    playerZ_ += moveZ * kMoveSpeed;

    // Re-fetch chunks when the player moves far enough from the snapshot centre
    maybeRechunk();
}

void InGameScreen::maybeRechunk() {
    // Promote a completed background fetch first
    if (pendingSnapshot_.valid() &&
        pendingSnapshot_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto newSnapshot = pendingSnapshot_.get();
        if (newSnapshot && newSnapshot->isValid()) {
            snapshot_ = std::move(newSnapshot);
            snapshotCentreX_ = snapshot_->originX + snapshot_->width  / 2;
            snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth  / 2;
        }
    }

    // Don't fire another request while:
    //   (a) a world fetch is still in flight, or
    //   (b) the renderer is still building the mesh for the current snapshot.
    // Waiting for the mesh means we never swap snapshots mid-build, which
    // eliminates the one-frame flicker where the old mesh (possibly missing
    // a tree) re-appears between the upload of snapshot N and snapshot N+1.
    if (pendingSnapshot_.valid()) return;
    if (gameRenderer_ && gameRenderer_->isMeshPending()) return;

    const int dx = static_cast<int>(playerX_) - snapshotCentreX_;
    const int dz = static_cast<int>(playerZ_) - snapshotCentreZ_;
    if (std::abs(dx) < kRechunkThreshold && std::abs(dz) < kRechunkThreshold) return;

    // Capture what we need for the background thread
    const std::int64_t seed    = worldSeed_;
    const double       px      = playerX_;
    const double       pz      = playerZ_;
    const int          rdist   = kRenderDistance;
    const auto saveHandler = saveHandler_;

    pendingSnapshot_ = std::async(std::launch::async,
        [seed, px, pz, rdist, saveHandler, rev = nextRevision_++]() -> std::shared_ptr<network::WorldSnapshot> {
            auto snap = std::make_shared<network::WorldSnapshot>();
            const int chunkX = static_cast<int>(std::floor(px / 16.0));
            const int chunkZ = static_cast<int>(std::floor(pz / 16.0));
            snap->originX = (chunkX - rdist) * 16;
            snap->originZ = (chunkZ - rdist) * 16;
            snap->minY = 0;
            snap->width = (rdist * 2 + 1) * 16;
            snap->depth = (rdist * 2 + 1) * 16;
            snap->height = 256;
            snap->blocks.resize(static_cast<std::size_t>(snap->width) * snap->depth * snap->height);
            snap->biomes.resize(static_cast<std::size_t>(snap->width) * snap->depth);
            if (!saveHandler || !saveHandler->loadOrGenerateChunks(*snap, seed)) {
                std::cerr << "Re-chunk failed: could not load or save chunk data" << std::endl;
                return nullptr;
            }
            snap->revision = rev;
            return snap;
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
