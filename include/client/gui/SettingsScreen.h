#pragma once

#include "client/GameOptions.h"
#include "client/MusicTracker.h"
#include "client/gui/Screen.h"

#include <functional>
#include <memory>
#include <string>

namespace Client {

class MusicTracker;

namespace Gui {

class SettingsScreen final : public Screen {
public:
    using DoneAction = std::function<void()>;
    using OpenScreenAction = std::function<void(std::shared_ptr<Screen>)>;

    SettingsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen, MusicTracker* musicTracker = nullptr);
    void setSelf(std::shared_ptr<Screen> self);
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;

protected:
    void initWidgets() override;

private:
    GameOptions& options_;
    DoneAction onDone_;
    OpenScreenAction openScreen_;
    std::weak_ptr<Screen> self_;
    MusicTracker* musicTracker_;
    std::string statusMessage_;
};

}

}
