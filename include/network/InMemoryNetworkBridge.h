#pragma once

#include "network/Packet.h"
#include "network/PacketByteBuf.h"
#include "network/NetworkConnection.h"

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
        InMemoryNetworkBridge() {
            clientEncoder_.setState(NetworkState::PLAY);
            serverDecoder_.setState(NetworkState::PLAY);
            serverDecoder_.setSide(NetworkSide::SERVERBOUND);
            serverDecoder_.setPacketHandler([this](std::unique_ptr<Packet> packet) {
                if (packet && clientToServerCallback_) clientToServerCallback_(*packet);
            });

            serverEncoder_.setState(NetworkState::PLAY);
            clientDecoder_.setState(NetworkState::PLAY);
            clientDecoder_.setSide(NetworkSide::CLIENTBOUND);
            clientDecoder_.setPacketHandler([this](std::unique_ptr<Packet> packet) {
                if (packet && serverToClientCallback_) serverToClientCallback_(*packet);
            });
        }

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
        const auto frame = clientEncoder_.encodePacket(packet);
        serverDecoder_.feed(frame.data(), frame.size());
    }

    // Server sends to client
    void sendServerToClient(const Packet& packet) {
        const auto frame = serverEncoder_.encodePacket(packet);
        clientDecoder_.feed(frame.data(), frame.size());
    }

private:
    ClientToServerCallback clientToServerCallback_;
    ServerToClientCallback serverToClientCallback_;
    NetworkConnection clientEncoder_;
    NetworkConnection serverDecoder_;
    NetworkConnection serverEncoder_;
    NetworkConnection clientDecoder_;
};

} // namespace network
