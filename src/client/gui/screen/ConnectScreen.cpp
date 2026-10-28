#include "client/gui/screen/ConnectScreen.h"
#include "client/gui/screen/DisconnectedScreen.h"
#include "network/packet/HandshakeC2SPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/KeepAliveC2SPacket.h"

#include <algorithm>
#include <chrono>

namespace Client::Gui {

ConnectScreen::ConnectScreen(std::shared_ptr<Screen> parent, const ServerInfo& serverInfo, const std::string& username, ConnectResultCallback callback)
    : Screen("connect")
    , parent_(std::move(parent))
    , serverInfo_(serverInfo)
    , username_(username)
    , callback_(std::move(callback)) {

    // Parse address to get host and port
    std::string address = serverInfo_.ip;
    int port = serverInfo_.port;

    connect(address, port);
}

void ConnectScreen::init(int width, int height) {
    Screen::init(width, height);

    // In Java: addButton(cancelButton)
    // Cancel button to abort connection
    auto cancelButton = std::make_shared<ButtonWidget>(
        width_ / 2 - 100, height_ / 4 + 120 + 12, 200, 40,
        "Cancel",
        [this] {
            connectingCancelled_ = true;
            if (connection_) {
                connection_->disconnect("Connection aborted");
            }
            if (callback_) {
                callback_(false, "Connection aborted");
            }
        });
    addButton(cancelButton);
}

void ConnectScreen::tick() {
    // In Java: if (connection != null && connection.isOpen()) connection.tick()
    if (connection_ && connection_->isOpen()) {
        // Connection is active, tick it
    } else if (connection_) {
        // Connection closed
        setStatus("Connection closed");
    }
}

void ConnectScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // Draw background
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff18202au);
    }

    // Draw status text centered
    if (context.text) {
        context.text(status_, width_ / 2 - 100, height_ / 2 - 50, 0xFFFFFF, true, 200);
    }

    Screen::render(context, mouseX, mouseY);
}

void ConnectScreen::removed() {
    // Cleanup when screen is removed
    if (connection_) {
        connection_->disconnect();
    }
}

void ConnectScreen::connect(const std::string& address, int port) {
    setStatus("Connecting to " + address + ":" + std::to_string(port) + "...");

    connection_ = std::make_shared<network::ClientConnection>();

    // Set up packet handler to receive packets from server
    connection_->getNetworkConnection().setPacketHandler([this](std::unique_ptr<network::Packet> packet) {
        // Handle KeepAliveS2CPacket
        if (auto keepAlive = dynamic_cast<network::packet::s2c::play::KeepAliveS2CPacket*>(packet.get())) {
            // Respond with KeepAliveC2SPacket
            network::packet::c2s::play::KeepAliveC2SPacket response;
            response.id = keepAlive->id;
            connection_->send(response);
            setStatus("Keep-alive response sent");
        }
    });

    // In Java: ClientConnection.connect(address, port, minecraft.options.shouldUseNativeTransport())
    // Copy callback to ensure it's valid
    auto callbackCopy = callback_;
    connection_->connect(address, port, [this, callbackCopy, address, port](bool success, const std::string& error) {
        if (connectingCancelled_) {
            return;
        }

        if (!success) {
            setStatus("Connection failed: " + error);
            if (callbackCopy) {
                callbackCopy(false, error);
            }
            return;
        }

        setStatus("Connected! Sending handshake...");

        // In Java: connection.setPacketListener(new ClientLoginNetworkHandler(...))
        // TODO: Set up packet listener for login phase

        // In Java: connection.send(new HandshakeC2SPacket(address, port, NetworkState.LOGIN))
        network::packet::c2s::handshake::HandshakeC2SPacket handshake;
        handshake.address = address;
        handshake.port = port;
        handshake.nextState = network::NetworkState::LOGIN;
        connection_->send(handshake);

        // In Java: connection.send(new LoginHelloC2SPacket(profile))
        network::packet::c2s::login::LoginHelloC2SPacket loginHello;
        loginHello.playerName = username_;
        connection_->send(loginHello);

        setStatus("Waiting for server response...");

        // For now, consider connection successful after sending packets
        if (callbackCopy) {
            callbackCopy(true, "");
        }
    });
}

void ConnectScreen::setStatus(const std::string& status) {
    status_ = status;
}

} // namespace Client::Gui
