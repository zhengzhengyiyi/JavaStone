#include "client/gui/SplashScreen.h"
#include "client/MinecraftClient.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {

namespace {

constexpr unsigned int WHITE = 0xFFFFFFFF;
constexpr unsigned int BLACK = 0xFF000000;
constexpr unsigned int RED = 0xFFFF0000;

float clamp(float value, float min, float max) {
    return std::max(min, std::min(max, value));
}

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

unsigned int makeColor(unsigned int red, unsigned int green, unsigned int blue, unsigned int alpha) {
    return (alpha << 24) | (red << 16) | (green << 8) | blue;
}

void fillRectangle(const DrawContext& context, int x, int y, int width, int height, unsigned int color) {
    if (context.fill) {
        context.fill(x, y, width, height, color);
    }
}

}

SplashScreen::SplashScreen(MinecraftClient* client,
                           std::shared_ptr<Resource::ResourceReloadMonitor> reloadMonitor,
                           CompletionCallback onComplete,
                           bool fadeEffect)
    : client_(client)
    , reloadMonitor_(std::move(reloadMonitor))
    , onComplete_(std::move(onComplete))
    , fadeEffect_(fadeEffect) {}

void SplashScreen::render(const DrawContext& context, double mouseX, double mouseY, float delta) {
    if (!reloadMonitor_ || !client_) return;

    const auto now = std::chrono::steady_clock::now();

    // Calculate fade time
    float fadeTime = -1.0f;
    if (completeStarted_) {
        const auto elapsed = std::chrono::duration<float, std::milli>(now - completeStartTime_);
        fadeTime = elapsed.count() / 1000.0f;
    }

    // Calculate fade effect time
    float fadeEffectTime = -1.0f;
    if (fadeEffect_ && fadeStarted_) {
        const auto elapsed = std::chrono::duration<float, std::milli>(now - fadeStartTime_);
        fadeEffectTime = elapsed.count() / 500.0f;
    }

    // Start fade effect if conditions are met
    if (fadeEffect_ && reloadMonitor_->isPrepareStageComplete() && !fadeStarted_) {
        fadeStartTime_ = now;
        fadeStarted_ = true;
    }

    int screenWidth = client_->getScreenWidth();
    int screenHeight = client_->getScreenHeight();

    float alpha = 1.0f;

    // Re-enable background fill only
    if (fadeTime >= 1.0f) {
        // Fade out complete
        const float fadeOutAlpha = 1.0f - clamp(fadeTime - 1.0f, 0.0f, 1.0f);
        const int alphaValue = static_cast<int>(fadeOutAlpha * 255.0f);
        fillRectangle(context, 0, 0, screenWidth, screenHeight,
                     makeColor(255, 255, 255, alphaValue));
        alpha = fadeOutAlpha;
    } else if (fadeEffect_) {
        // Fade effect
        const float fadeAlpha = clamp(fadeEffectTime, 0.15f, 1.0f);
        const int alphaValue = static_cast<int>(fadeAlpha * 255.0f);
        fillRectangle(context, 0, 0, screenWidth, screenHeight,
                     makeColor(255, 255, 255, alphaValue));
        alpha = clamp(fadeEffectTime, 0.0f, 1.0f);
    } else {
        // Red background
        fillRectangle(context, 0, 0, screenWidth, screenHeight, RED);
        alpha = 1.0f;
    }

    // Render logo
    const int logoX = (screenWidth - 256) / 2;
    const int logoY = (screenHeight - 256) / 2;
    if (context.image) {
        context.image("minecraft/textures/gui/title/mojang.png",
                     logoX, logoY, 256, 256,
                     0, 0, 512, 512, 512, 512,
                     makeColor(255, 255, 255, 255));
    }

    // Render the startup task list (what Minecraft is doing while loading).
    if (context.text) {
        const auto tasks = reloadMonitor_->getStartupTasks();
        if (!tasks.empty()) {
            constexpr int lineHeight = 10;
            const int barY = screenHeight * 3 / 4;
            int startY = screenHeight / 2 + 140;
            const int needed = static_cast<int>(tasks.size()) * lineHeight;
            if (startY + needed > barY - 14)
                startY = barY - 14 - needed;
            if (startY < screenHeight / 2 + 134)
                startY = screenHeight / 2 + 134;
            int index = 0;
            for (const auto& task : tasks) {
                const char* marker = task.state == Resource::StartupTask::State::Done ? "[x] "
                    : task.state == Resource::StartupTask::State::Running ? "[>] " : "[ ] ";
                const unsigned int color =
                    task.state == Resource::StartupTask::State::Done ? 0xFF888888u :
                    task.state == Resource::StartupTask::State::Running ? 0xFFFFFFFFu : 0xFF555555u;
                context.text(std::string(marker) + task.name,
                             screenWidth / 2, startY + index * lineHeight,
                             color, true, 1);
                ++index;
            }
        }
    }

    // Update and render progress bar
    const float progress = reloadMonitor_->getProgress();
    smoothedProgress_ = smoothedProgress_ * 0.95f + progress * 0.05f;

    if (fadeTime < 1.0f) {
        renderProgressBar(context,
                          screenWidth / 2 - 150,
                          screenHeight * 3 / 4,
                          screenWidth / 2 + 150,
                          screenHeight * 3 / 4 + 5,
                          smoothedProgress_,
                          1.0f - clamp(fadeTime, 0.0f, 1.0f));
    }

    // Remove overlay after fade out
    // Don't call setOverlay(nullptr) as it causes segfault
    // Let the main loop handle it via the completion callback

    // Trigger completion when reload is done
    if (!completeStarted_ && reloadMonitor_->isApplyStageComplete()) {
        reloadMonitor_->throwExceptions();
        completeStartTime_ = now;
        completeStarted_ = true;
        if (onComplete_) {
            onComplete_();
        }
    }
}

void SplashScreen::renderProgressBar(const DrawContext& context, int minX, int minY, int maxX, int maxY,
                                    float progress, float fadeAmount) {
    const int barWidth = static_cast<int>((maxX - minX - 2) * clamp(progress, 0.0f, 1.0f));

    // Dark border, dim track, bright fill — visible over the dark clear color.
    fillRectangle(context, minX - 1, minY - 1, maxX + 1, maxY + 1, BLACK);
    fillRectangle(context, minX, minY, maxX, maxY, makeColor(40, 40, 40, 255));
    fillRectangle(context, minX + 1, minY + 1, minX + barWidth, maxY - 1, WHITE);
    (void)fadeAmount;
}

void SplashScreen::registerLogoTexture(MinecraftClient* client) {
    // TODO: Register the mojang logo texture with the texture manager
    // This would be similar to the Java version's method_18819
}

}
