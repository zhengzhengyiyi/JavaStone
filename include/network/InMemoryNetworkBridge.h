#pragma once

#include "network/Packet.h"
#include "network/PacketByteBuf.h"

#include <functional>
#include <memory>
#include <queue>
#include <mutex>

namespace network {

/**
 * In-memory network bridge for testing network integration
 * Connects client and server handlers without actual TCP sockets
 */
class InMemoryNetworkBridge {
public:
    using ClientToServerCallback = std::function<void(const Packet&)>;
    using ServerToClientCallback = std::function<void(const Packet&)>;

    void setClientToServerCallback(ClientToServerCallback callback) {
        clientToServerCallback_ = std::move(callback);
    }

    void setServerToClientCallback(ServerToClientCallback callback) {
        serverToClientCallback_ = std::move(callback);
    }

    // Client sends to server
    void sendClientToServer(const Packet& packet) {
        if (clientToServerCallback_) {
            clientToServerCallback_(packet);
        }
    }

    // Server sends to client
    void sendServerToClient(const Packet& packet) {
        if (serverToClientCallback_) {
            serverToClientCallback_(packet);
        }
    }

private:
    ClientToServerCallback clientToServerCallback_;
    ServerToClientCallback serverToClientCallback_;
};

} // namespace network
