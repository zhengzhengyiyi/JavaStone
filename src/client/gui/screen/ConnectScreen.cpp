#include "client/gui/screen/ConnectScreen.h"
#include "client/gui/screen/DisconnectedScreen.h"
#include "network/packet/HandshakeC2SPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/LoginQueryResponseC2SPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/KeepAliveC2SPacket.h"
#include "network/packet/ClientSettingsC2SPacket.h"
#include "network/packet/DisconnectS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/TeleportConfirmC2SPacket.h"

#include "util/Logger.h"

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
    if (!transitioned_ && joinStart_.time_since_epoch().count() != 0) {
        const auto elapsed = std::chrono::steady_clock::now() - joinStart_;
        if (elapsed >= std::chrono::seconds(30)) {
            std::string stage = "login";
            if (loginComplete_) stage = "GameJoin";
            if (gameJoined_) stage = "PlayerPositionAndLook";
            const std::string reason = "Timed out waiting for " + stage + " after 30 seconds";
            setStatus(reason);
            transitioningTimeout_ = true;
            transitioned_ = true;
            if (connection_) connection_->disconnect(reason);
            if (callback_) callback_(false, reason, nullptr, MultiplayerJoinData{});
            return;
        }
    }
    if (connection_ && connection_->isOpen()) {
        // Connection is active.
    } else if (connection_ && connected_ && !transitioned_ && !connectingCancelled_) {
        // The socket closed before we finished logging in.
        const std::string& reason = connectError_.empty() ? "Connection closed" : connectError_;
        setStatus(reason);
        transitioned_ = true;
        if (callback_) callback_(false, reason, nullptr, MultiplayerJoinData{});
    }

    // Enter after GameJoin and the normal post-login settle window. If
    // PlayerPositionAndLook arrives, it is applied immediately and supersedes
    // the fallback spawn. This matches the client state machine for servers
    // that delay the first teleport while still streaming join chunks.
    const bool positionReady = positionReceived_;
    const bool gameJoinSettled = gameJoinReceived_.time_since_epoch().count() != 0 &&
        std::chrono::steady_clock::now() - gameJoinReceived_ >= std::chrono::milliseconds(1500);
    if (gameJoined_ && (positionReady || gameJoinSettled) && !transitioned_) {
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
    joinStart_ = std::chrono::steady_clock::now();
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

            if (auto loginQuery = dynamic_cast<network::packet::c2s::login::LoginQueryResponseC2SPacket*>(packet.get())) {
                conn->send(*loginQuery);
                return;
            }

            if (auto login = dynamic_cast<network::packet::s2c::login::LoginSuccessS2CPacket*>(packet.get())) {
                util::Logger::debug("Net", "1.16.1 login success for " + login->playerName);
                nc.setState(network::NetworkState::PLAY);
                join_.playerName = login->playerName;
                join_.playerUuid = login->playerId;
                loginComplete_ = true;
                return;
            }

            if (auto join = dynamic_cast<network::packet::s2c::play::GameJoinS2CPacket*>(packet.get())) {
                if (gameJoinReceived_.time_since_epoch().count() == 0)
                    gameJoinReceived_ = std::chrono::steady_clock::now();
                util::Logger::debug("Net", "1.16.1 GameJoin received: entity=" + std::to_string(join->entityId) +
                    " viewDistance=" + std::to_string(join->viewDistance));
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
                network::packet::c2s::play::ClientSettingsC2SPacket settings;
                settings.language = "en_us";
                settings.viewDistance = 8;
                settings.chatVisibility = 0;
                settings.chatColors = true;
                settings.playerModelBitMask = 0x7f;
                settings.mainArm = 1;
                conn->send(settings);
                return;
            }

            if (nc.getState() == network::NetworkState::PLAY && packet->getId() == 0x3D) {
                nc.bufferEarlyPacket(std::move(packet));
                return;
            }

            if (auto position = dynamic_cast<network::packet::s2c::play::PlayerPositionLookS2CPacket*>(packet.get())) {
                util::Logger::debug("Net", "1.16.1 PlayerPositionAndLook received: teleport=" +
                    std::to_string(position->teleportId));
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
        loginHello.playerName = username_;
        connection_->send(loginHello);

        setStatus("Logging in...");
    });
}

void ConnectScreen::setStatus(const std::string& status) {
    status_ = status;
}

} // namespace Client::Gui
