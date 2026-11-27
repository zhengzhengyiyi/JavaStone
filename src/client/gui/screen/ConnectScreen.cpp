#include "client/gui/screen/ConnectScreen.h"
#include "client/gui/screen/DisconnectedScreen.h"
#include "network/packet/HandshakeC2SPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/KeepAliveC2SPacket.h"
#include "network/packet/ClientSettingsC2SPacket.h"
#include "network/packet/DisconnectS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/TeleportConfirmC2SPacket.h"

#include <algorithm>
#include <cctype>

namespace Client::Gui {

ConnectScreen::ConnectScreen(std::shared_ptr<Screen> parent, const ServerInfo& serverInfo, const std::string& username, ConnectResultCallback callback)
    : Screen("connect")
    , parent_(std::move(parent))
    , serverInfo_(serverInfo)
    , username_(username)
    , callback_(std::move(callback)) {

    // Parse address to get host and port
    const std::string address = serverInfo_.ip;
    const int port = serverInfo_.port;

    connect(address, port);
}

void ConnectScreen::init(int width, int height) {
    Screen::init(width, height);

    // Cancel button to abort the connection.
    auto cancelButton = std::make_shared<ButtonWidget>(
        width_ / 2 - 100, height_ / 4 + 120 + 12, 200, 40,
        "Cancel",
        [this] {
            connectingCancelled_ = true;
            transitioned_ = true; // prevent removed() from double-reporting
            if (connection_) connection_->disconnect("Connection aborted");
            if (callback_) callback_(false, "Connection aborted", nullptr, MultiplayerJoinData{});
        });
    addButton(cancelButton);
}

void ConnectScreen::tick() {
    if (connection_ && connection_->isOpen()) {
        // Connection is active.
    } else if (connection_ && connected_ && !transitioned_ && !connectingCancelled_) {
        // The socket closed before we finished logging in.
        const std::string& reason = connectError_.empty() ? "Connection closed" : connectError_;
        setStatus(reason);
        transitioned_ = true;
        if (callback_) callback_(false, reason, nullptr, MultiplayerJoinData{});
    }

    // Transition into the world once the server has sent GameJoin AND the
    // first PlayerPositionLook — the snapshot must be centred on the real
    // spawn or every streamed chunk lands outside its bounds. This runs
    // on the main thread (tick) so screen creation is safe; the join data
    // was written on the receive thread before the flags were set.
    if (gameJoined_ && positionReceived_ && !transitioned_) {
        transitioned_ = true;
        if (callback_) callback_(true, "", connection_, join_);
    }
}

void ConnectScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff18202au);
    }

    if (context.text) {
        context.text(status_, width_ / 2 - 100, height_ / 2 - 50, 0xFFFFFF, true, 200);
    }

    Screen::render(context, mouseX, mouseY);
}

void ConnectScreen::removed() {
    // If we successfully handed the connection off to the in-game screen, keep
    // it alive. Otherwise clean up.
    if (!transitioned_ && connection_) {
        connection_->disconnect();
    }
}

void ConnectScreen::connect(const std::string& address, int port) {
    setStatus("Connecting to " + address + ":" + std::to_string(port) + "...");

    connection_ = std::make_shared<network::ClientConnection>();

    // Drive the handshake -> login -> play state machine on the client side.
    // The handler runs on the socket receive thread.
    std::weak_ptr<network::ClientConnection> weakConn = connection_;
    connection_->getNetworkConnection().setPacketHandler(
        [this, weakConn](std::unique_ptr<network::Packet> packet) {
            if (!packet) return;
            auto conn = weakConn.lock();
            if (!conn) return;
            auto& nc = conn->getNetworkConnection();

            if (auto disconnect = dynamic_cast<network::packet::DisconnectS2CPacket*>(packet.get())) {
                connectError_ = disconnect->reason;
                return;
            }

            if (auto login = dynamic_cast<network::packet::s2c::login::LoginSuccessS2CPacket*>(packet.get())) {
                nc.setState(network::NetworkState::PLAY);
                join_.playerName = login->playerName;
                join_.playerUuid = login->playerId;
                loginComplete_ = true;
                network::packet::c2s::play::ClientSettingsC2SPacket settings;
                settings.viewDistance = 8;
                conn->send(settings);
                return;
            }

            if (auto join = dynamic_cast<network::packet::s2c::play::GameJoinS2CPacket*>(packet.get())) {
                // Write all join data before publishing the flag.
                MultiplayerJoinData data;
                data.worldSeed = join->worldSeed;
                data.spawnX = join->spawnX;
                data.spawnY = join->spawnY;
                data.spawnZ = join->spawnZ;
                data.spawnYaw = join->spawnYaw;
                data.spawnPitch = join->spawnPitch;
                data.viewDistance = std::max(2, std::min(join->viewDistance, 32));
                data.gameMode = join->gameMode;
                data.levelName = join->levelName.empty() ? serverInfo_.name : join->levelName;
                data.playerName = join_.playerName.empty() ? username_ : join_.playerName;
                data.playerUuid = join_.playerUuid;
                data.entityId = join->entityId;
                join_ = data;
                gameJoined_ = true;
                return;
            }

            if (auto position = dynamic_cast<network::packet::s2c::play::PlayerPositionLookS2CPacket*>(packet.get())) {
                join_.spawnX = position->x;
                join_.spawnY = position->y;
                join_.spawnZ = position->z;
                join_.spawnYaw = position->yaw;
                join_.spawnPitch = position->pitch;
                positionReceived_ = true;
                network::packet::c2s::play::TeleportConfirmC2SPacket confirm;
                confirm.teleportId = position->teleportId;
                conn->send(confirm);
                return;
            }

            if (auto keepAlive = dynamic_cast<network::packet::s2c::play::KeepAliveS2CPacket*>(packet.get())) {
                network::packet::c2s::play::KeepAliveC2SPacket response;
                response.id = keepAlive->id;
                conn->send(response);
                return;
            }

            // Unrecognized PLAY-state packets (above all the initial ChunkData
            // stream) are buffered on the connection and replayed once the
            // in-game screen installs its real handler — dropping them here
            // left permanent holes in the world. Login-phase stragglers are
            // still ignored.
            if (nc.getState() == network::NetworkState::PLAY) {
                nc.bufferEarlyPacket(std::move(packet));
            }
        });

    connection_->setDisconnectCallback([this](const std::string& /*reason*/) {
        if (!connectingCancelled_ && !transitioned_ && connectError_.empty()) {
            connectError_ = "Connection lost";
        }
    });

    connection_->connect(address, port, [this, address, port](bool success, const std::string& error) {
        if (connectingCancelled_) return;

        if (!success) {
            setStatus("Connection failed: " + error);
            transitioned_ = true;
            if (callback_) callback_(false, error, nullptr, MultiplayerJoinData{});
            return;
        }

        setStatus("Connected! Sending handshake...");
        connected_ = true;

        // In Java: connection.send(new HandshakeC2SPacket(address, port, LOGIN))
        network::packet::c2s::handshake::HandshakeC2SPacket handshake;
        handshake.protocolVersion = network::packet::c2s::handshake::JAVA_REFERENCE_PROTOCOL_VERSION;
        handshake.address = address;
        handshake.port = static_cast<std::uint16_t>(port);
        handshake.nextState = network::NetworkState::LOGIN;
        connection_->send(handshake);

        // Move to LOGIN so we decode the LoginSuccess response.
        connection_->getNetworkConnection().setState(network::NetworkState::LOGIN);

        // In Java: connection.send(new LoginHelloC2SPacket(profile))
        network::packet::c2s::login::LoginHelloC2SPacket loginHello;
        std::string loginName = username_;
        std::transform(loginName.begin(), loginName.end(), loginName.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        loginHello.playerName = loginName;
        connection_->send(loginHello);

        setStatus("Logging in...");
    });
}

void ConnectScreen::setStatus(const std::string& status) {
    status_ = status;
}

} // namespace Client::Gui
