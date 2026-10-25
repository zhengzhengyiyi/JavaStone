#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <memory>
#include <string>
#include <cstdint>

namespace Client::Gui {

class LevelLoadingScreen : public Screen {
public:
    enum class Reason {
        NEW_WORLD,
        LOAD_WORLD
    };

    using CompletionCallback = std::function<void()>;

    LevelLoadingScreen(CompletionCallback onComplete, Reason reason = Reason::NEW_WORLD,
                      const std::string& worldName = "", const std::string& gameMode = "survival",
                      std::int64_t worldSeed = 0);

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
    float progress_ = 0.0f;
    float smoothedProgress_ = 0.0f;
    bool completed_ = false;
};

}
