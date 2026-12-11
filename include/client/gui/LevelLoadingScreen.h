#pragma once

#include "client/gui/Screen.h"
#include "world/WorldGenProgress.h"

#include <functional>
#include <memory>
#include <string>
#include <cstdint>

namespace Client::Gui {

// Java LevelLoadingScreen: shown while the integrated server prepares the
// world. Renders the dirt background, a percentage readout and the
// WorldGenerationProgressTracker chunk-status map; completes when the
// world-entry work (readyPoll) reports finished, like Java blocking on
// !server.isLoading().
class LevelLoadingScreen : public Screen {
public:
    enum class Reason {
        NEW_WORLD,
        LOAD_WORLD
    };

    using CompletionCallback = std::function<void()>;
    // Returns true once the background world-entry work has finished.
    using ReadyPoll = std::function<bool()>;

    LevelLoadingScreen(CompletionCallback onComplete, Reason reason = Reason::NEW_WORLD,
                      const std::string& worldName = "", const std::string& gameMode = "survival",
                      std::int64_t worldSeed = 0,
                      std::shared_ptr<world::WorldGenProgressTracker> progress = {},
                      ReadyPoll readyPoll = {});

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void tick() override;
    bool shouldCloseOnEscape() const override { return false; }

    void setProgress(float progress);

    const std::string& getWorldName() const { return worldName_; }
    const std::string& getGameMode() const { return gameMode_; }
    std::int64_t getWorldSeed() const { return worldSeed_; }

private:
    CompletionCallback onComplete_;
    Reason reason_;
    std::string worldName_;
    std::string gameMode_;
    std::int64_t worldSeed_;
    std::shared_ptr<world::WorldGenProgressTracker> progressTracker_;
    ReadyPoll readyPoll_;
    float progress_ = 0.0f;
    bool completed_ = false;
};

}
