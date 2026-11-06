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

}

LevelLoadingScreen::LevelLoadingScreen(CompletionCallback onComplete, Reason reason,
                                       const std::string& worldName, const std::string& gameMode,
                                       std::int64_t worldSeed)
    : Screen("levelLoading"), onComplete_(std::move(onComplete)), reason_(reason),
      worldName_(worldName), gameMode_(gameMode), worldSeed_(worldSeed) {
    ::util::Logger::debug("World", std::string("LevelLoadingScreen constructed with reason: ")
              + (reason == Reason::NEW_WORLD ? "NEW_WORLD" : "LOAD_WORLD")
              + ", worldName: " + worldName + ", seed: " + std::to_string(worldSeed));
}

void LevelLoadingScreen::init(int width, int height) {
    Screen::init(width, height);
}

void LevelLoadingScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xffc6c6c6u);
        context.fill(0, 0, width_, height_, 0x60050505u);
    }

    const int centerX = width_ / 2;
    const int centerY = height_ / 2;

    if (context.text) {
        const std::string message = reason_ == Reason::NEW_WORLD
            ? "Generating new world..."
            : "Loading world...";
        context.text(message, centerX, centerY - 20, 0xffffffffu, true, 2);
    }

    // Render progress bar
    const int barWidth = 400;
    const int barHeight = 20;
    const int barX = centerX - barWidth / 2;
    const int barY = centerY + 20;

    if (context.fill) {
        // Background
        context.fill(barX, barY, barWidth, barHeight, 0xff000000u);
        // Progress
        const int progressWidth = static_cast<int>(barWidth * smoothedProgress_);
        context.fill(barX, barY, progressWidth, barHeight, 0xff80ff80u);
    }

    Screen::render(context, mouseX, mouseY);
}

void LevelLoadingScreen::tick() {
    // Auto-progress for world generation simulation
    if (progress_ < 1.0f) {
        progress_ += 0.02f; // Slower increment for visibility
        if (progress_ > 1.0f) progress_ = 1.0f;
    }

    // Smooth the progress value
    smoothedProgress_ += (progress_ - smoothedProgress_) * 0.1f;

    if (progress_ >= 1.0f && !completed_) {
        completed_ = true;
        ::util::Logger::debug("World", "LevelLoadingScreen: Progress complete, calling completion callback");
        if (onComplete_) {
            onComplete_();
        }
    }
}

void LevelLoadingScreen::setProgress(float progress) {
    progress_ = std::clamp(progress, 0.0f, 1.0f);
}

}
