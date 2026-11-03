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
    using VSyncAction = std::function<void(bool)>;

    SettingsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen,
                   MusicTracker* musicTracker = nullptr, VSyncAction onVSyncChanged = {});
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;

protected:
    void initWidgets() override;

private:
    GameOptions& options_;
    DoneAction onDone_;
    OpenScreenAction openScreen_;
    MusicTracker* musicTracker_;
    VSyncAction onVSyncChanged_;
    std::string statusMessage_;
};

}

}
