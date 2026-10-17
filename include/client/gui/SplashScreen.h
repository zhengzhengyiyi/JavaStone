#pragma once

#include "client/gui/Overlay.h"
#include "resource/ResourceReloadMonitor.h"

#include <chrono>
#include <functional>
#include <memory>

namespace Client {
class MinecraftClient;
}

namespace Client::Gui {

class SplashScreen : public Overlay {
public:
    using CompletionCallback = std::function<void()>;

    SplashScreen(MinecraftClient* client,
                 std::shared_ptr<Resource::ResourceReloadMonitor> reloadMonitor,
                 CompletionCallback onComplete,
                 bool fadeEffect);

    void render(const DrawContext& context, double mouseX, double mouseY, float delta) override;
    bool pausesGame() const override { return true; }

    static void registerLogoTexture(MinecraftClient* client);

private:
    void renderProgressBar(const DrawContext& context, int minX, int minY, int maxX, int maxY,
                          float progress, float fadeAmount);

    MinecraftClient* client_;
    std::shared_ptr<Resource::ResourceReloadMonitor> reloadMonitor_;
    CompletionCallback onComplete_;
    bool fadeEffect_;

    float smoothedProgress_ = 0.0f;
    std::chrono::steady_clock::time_point fadeStartTime_;
    std::chrono::steady_clock::time_point completeStartTime_;
    bool fadeStarted_ = false;
    bool completeStarted_ = false;
};

}
