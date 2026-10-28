#pragma once

#include "client/gui/Screen.h"
#include "client/gui/MultiplayerScreen.h"

#include <functional>
#include <string>
#include <memory>

namespace Client::Gui {

/**
 * Direct connect screen for multiplayer
 * Mirrors net.minecraft.client.gui.screen.DirectConnectScreen
 */
class DirectConnectScreen final : public Screen {
public:
    using ConnectCallback = std::function<void(bool success, const ServerInfo& serverInfo)>;

    DirectConnectScreen(ConnectCallback callback, ServerInfo serverInfo);

    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    void removed() override;

protected:
    void initWidgets() override;

private:
    void saveAndClose();
    void onAddressFieldChanged();

    ConnectCallback callback_;
    ServerInfo serverInfo_;
    std::shared_ptr<ButtonWidget> selectServerButton_;
    std::shared_ptr<TextFieldWidget> addressField_;
};

} // namespace Client::Gui
