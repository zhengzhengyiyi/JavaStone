#pragma once

#include "client/gui/Screen.h"
#include "client/gui/MultiplayerScreen.h"

#include <functional>
#include <memory>
#include <string>

namespace Client::Gui {

/**
 * Add/edit server screen
 * Mirrors net.minecraft.client.gui.screen.multiplayer.EditServerScreen
 */
class EditServerScreen final : public Screen {
public:
    using DoneCallback = std::function<void(bool success, const ServerInfo& serverInfo)>;

    EditServerScreen(DoneCallback callback, ServerInfo serverInfo, bool editing);

    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;

protected:
    void initWidgets() override;

private:
    void saveAndClose();
    void updateDoneButton();

    DoneCallback callback_;
    ServerInfo serverInfo_;
    bool editing_ = false;
    std::shared_ptr<TextFieldWidget> nameField_;
    std::shared_ptr<TextFieldWidget> addressField_;
    std::shared_ptr<ButtonWidget> doneButton_;
};

} // namespace Client::Gui
