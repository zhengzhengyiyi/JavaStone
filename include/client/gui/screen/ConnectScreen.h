#pragma once

#include "client/gui/Screen.h"
#include "client/gui/MultiplayerScreen.h"
#include "network/ClientConnection.h"

#include <memory>
#include <string>

namespace Client::Gui {

/**
 * Connect screen for multiplayer
 * Mirrors net.minecraft.client.gui.screen.ConnectScreen
 * Shows connection status while connecting to a server
 */
class ConnectScreen final : public Screen {
public:
    using ConnectResultCallback = std::function<void(bool success, const std::string& error)>;

    ConnectScreen(std::shared_ptr<Screen> parent, const ServerInfo& serverInfo, const std::string& username, ConnectResultCallback callback);

    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool shouldCloseOnEscape() const override { return false; }
    void removed() override;

private:
    void connect(const std::string& address, int port);
    void setStatus(const std::string& status);

    std::shared_ptr<Screen> parent_;
    ServerInfo serverInfo_;
    std::string username_;
    ConnectResultCallback callback_;
    std::shared_ptr<network::ClientConnection> connection_;
    bool connectingCancelled_ = false;
    std::string status_ = "Connecting...";
};

} // namespace Client::Gui
