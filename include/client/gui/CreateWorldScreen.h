#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <string>

namespace Client::Gui {

class CreateWorldScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    using CreateHandler = std::function<void(const std::string& worldName, const std::string& seed, const std::string& gameMode, bool cheatsEnabled)>;

    explicit CreateWorldScreen(BackHandler backHandler = {}, CreateHandler createHandler = {});

    void setSelf(std::shared_ptr<Screen> self);
    // Java CreateWorldScreen.recreateLevel(LevelProperties): prefills the form
    // from an existing world's properties. Must be called before init().
    void recreateLevel(const std::string& levelName, const std::string& seed,
                       const std::string& gameMode, bool cheatsEnabled);
    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void removed() override;

protected:
    void initWidgets() override;

private:
    void createWorld();
    void cancel();

    BackHandler backHandler_;
    CreateHandler createHandler_;
    std::weak_ptr<Screen> self_;
    
    std::string worldName_;
    std::string seed_;
    std::string gameMode_;
    bool cheatsEnabled_;
    int gameModeIndex_;
};

}
