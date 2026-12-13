#pragma once

#include "client/gui/Screen.h"
#include "client/gui/MultiplayerScreen.h"
#include "network/ClientConnection.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

namespace Client::Gui {

/**
 * Data received from the server in the GameJoin packet, handed to the client
 * when the login completes so it can build the in-game screen.
 */
struct MultiplayerJoinData {
    std::int64_t worldSeed = 0;
    double spawnX = 0.0;
    double spawnY = 80.0;
    double spawnZ = 0.0;
    float spawnYaw = 0.0f;
    float spawnPitch = 0.0f;
    int viewDistance = 8;
    int gameMode = 0;
    std::string levelName;
    std::string playerName;
    std::string playerUuid;
    // Server-assigned entity id for the local player (GameJoin.entityId) —
    // used to recognise EntityVelocityUpdate packets aimed at ourselves.
    std::int32_t entityId = -1;
};

/**
 * Connect screen for multiplayer
 * Mirrors net.minecraft.client.gui.screen.ConnectScreen
 * Shows connection status while connecting to a server and drives the real
 * handshake -> login -> play flow over a TCP socket.
 */
class ConnectScreen final : public Screen {
public:
    using ConnectResultCallback = std::function<void(bool success, const std::string& error,
        std::shared_ptr<network::ClientConnection> connection, const MultiplayerJoinData& join)>;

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

    // Login state, updated from the socket receive thread and read from tick().
    std::atomic<bool> connected_{false};
    std::atomic<bool> loginComplete_{false};
    std::atomic<bool> gameJoined_{false};
    // First PlayerPositionLook received — required before entering the
    // world so the chunk snapshot is centred on the real spawn position
    // (GameJoin carries no coordinates in this protocol version).
    std::atomic<bool> positionReceived_{false};
    std::atomic<bool> transitioned_{false};
    MultiplayerJoinData join_;
    std::string connectError_;
    std::chrono::steady_clock::time_point joinStart_;
    std::chrono::steady_clock::time_point gameJoinReceived_;
    bool transitioningTimeout_ = false;
};

} // namespace Client::Gui
