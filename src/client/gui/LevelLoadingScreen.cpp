#include "client/gui/LevelLoadingScreen.h"
#include "util/Logger.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

constexpr const char* kBackgroundTexture = "minecraft/textures/gui/options_background.png";

// Java LevelLoadingScreen.STATUS_TO_COLOR: chunk status -> RGB (alpha is
// OR'd with 0xFF000000 at draw time). None maps to 0 like Java's
// defaultReturnValue.
unsigned int statusColor(world::WorldGenStatus status) {
    switch (status) {
    case world::WorldGenStatus::None:               return 0x000000u;
    case world::WorldGenStatus::Empty:              return 0x545454u;
    case world::WorldGenStatus::StructureStarts:    return 0x999999u;
    case world::WorldGenStatus::StructureReferences:return 6250897u;
    case world::WorldGenStatus::Biomes:             return 8434258u;
    case world::WorldGenStatus::Noise:              return 0xD1D1D1u;
    case world::WorldGenStatus::Surface:            return 7497737u;
    case world::WorldGenStatus::Carvers:            return 7169628u;
    case world::WorldGenStatus::LiquidCarvers:      return 3159410u;
    case world::WorldGenStatus::Features:           return 2213376u;
    case world::WorldGenStatus::Light:              return 0xCCCCCCu;
    case world::WorldGenStatus::Spawn:              return 15884384u;
    case world::WorldGenStatus::Heightmaps:         return 0xEEEEEEu;
    case world::WorldGenStatus::Full:               return 0xFFFFFFu;
    }
    return 0u;
}

// Java LevelLoadingScreen.drawChunkMap(progressProvider, cx, cy, 2, 0) —
// enlarged here (chunkSize 4, gap 1) so the status map reads at normal
// window sizes.
void drawChunkMap(const world::WorldGenProgressTracker& progress,
                  const DrawContext& context, int centerX, int centerY) {
    const int chunkSize = 4;
    const int gap = 1;
    const int j = chunkSize + gap;
    const int size = progress.getSize();
    const int n = size * j - gap;
    const int o = centerX - n / 2;
    const int p = centerY - n / 2;
    for (int s = 0; s < size; ++s) {
        for (int t = 0; t < size; ++t) {
            const unsigned int color =
                0xFF000000u | statusColor(progress.getChunkStatus(s, t));
            if (context.fill) {
                context.fill(o + s * j, p + t * j, chunkSize, chunkSize, color);
            }
        }
    }
}

}

LevelLoadingScreen::LevelLoadingScreen(CompletionCallback onComplete, Reason reason,
                                       const std::string& worldName, const std::string& gameMode,
                                       std::int64_t worldSeed,
                                       std::shared_ptr<world::WorldGenProgressTracker> progress,
                                       ReadyPoll readyPoll)
    : Screen("levelLoading"), onComplete_(std::move(onComplete)), reason_(reason),
      worldName_(worldName), gameMode_(gameMode), worldSeed_(worldSeed),
      progressTracker_(std::move(progress)), readyPoll_(std::move(readyPoll)) {
    ::util::Logger::debug("World", std::string("LevelLoadingScreen constructed with reason: ")
              + (reason == Reason::NEW_WORLD ? "NEW_WORLD" : "LOAD_WORLD")
              + ", worldName: " + worldName + ", seed: " + std::to_string(worldSeed));
}

void LevelLoadingScreen::init(int width, int height) {
    Screen::init(width, height);
}

void LevelLoadingScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // Java renderBackground(): tiled options_background (dirt) texture.
    if (context.image) {
        for (int y = 0; y < height_; y += 32) {
            for (int x = 0; x < width_; x += 32) {
                context.image(kBackgroundTexture, x, y,
                              std::min(32, width_ - x), std::min(32, height_ - y),
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
        }
    } else if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff202020u);
    }

    const int centerX = width_ / 2;
    const int centerY = height_ / 2;

    if (progressTracker_) {
        // Java: chunk map at (width/2, height/2 + 30), percent text above
        // it — both enlarged for readability.
        drawChunkMap(*progressTracker_, context, centerX, centerY + 34);
        const std::string percent =
            std::to_string(std::clamp(progressTracker_->getProgressPercentage(), 0, 100)) + "%";
        if (context.text) {
            context.text(percent, centerX, centerY - 16 - 34, 0xffffffffu, true, 2);
        }
    } else if (context.text) {
        const std::string message = reason_ == Reason::NEW_WORLD
            ? "Generating new world..."
            : "Loading world...";
        context.text(message, centerX, centerY, 0xffffffffu, true, 2);
    }

    Screen::render(context, mouseX, mouseY);
}

void LevelLoadingScreen::tick() {
    // Java blocks on !server.isLoading(): complete once the background
    // world-entry work reports finished. Without a ready poll (callers
    // that did the work inline) fall back to completing immediately.
    if (!completed_ && (!readyPoll_ || readyPoll_())) {
        completed_ = true;
        ::util::Logger::debug("World", "LevelLoadingScreen: world entry ready, completing");
        if (onComplete_) {
            onComplete_();
        }
    }
}

void LevelLoadingScreen::setProgress(float progress) {
    progress_ = std::clamp(progress, 0.0f, 1.0f);
}

}
