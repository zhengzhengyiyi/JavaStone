#pragma once

#include "network/NetworkConnection.h"
#include "network/Packet.h"
#include "network/socket_compat.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace network {

/**
 * Represents a single connected client on the server side.
 *
 * Mirrors net.minecraft.network.ClientConnection from the server's point of
 * view: it owns the TCP socket to one client, decodes incoming client->server
 * (SERVERBOUND) packets, and encodes outgoing server->client packets over the
 * same socket. The dedicated server / hosted game routes packets through this
 * object instead of the in-memory bridge used for singleplayer.
 */
class RemoteClientConnection {
public:
    using PacketHandler = std::function<void(std::unique_ptr<Packet>)>;
    using DisconnectCallback = std::function<void()>;

    explicit RemoteClientConnection(Socket socket);
    ~RemoteClientConnection();

    RemoteClientConnection(const RemoteClientConnection&) = delete;
    RemoteClientConnection& operator=(const RemoteClientConnection&) = delete;

    /// Begin the background receive loop. Called once after construction.
    void start();

    /// Stop the receive thread and close the socket.
    void close();

    /// Encode and send a packet to this client.
    void send(const Packet& packet);

    /// Set the handler that receives decoded client->server packets.
    void setPacketHandler(PacketHandler handler);

    /// Set a callback invoked once when the client disconnects.
    void setDisconnectCallback(DisconnectCallback callback);

    /// Access the codec/state so the server can drive handshake/login states.
    NetworkConnection& getNetworkConnection() { return networkConnection_; }

    bool isOpen() const { return open_; }

private:
    void receiveThread();

    Socket socket_ = kInvalidSocket;
    std::atomic<bool> open_{false};
    std::thread receiveThread_;
    NetworkConnection networkConnection_;
    std::mutex sendMutex_;
    PacketHandler packetHandler_;
    DisconnectCallback disconnectCallback_;
};

/**
 * Server-side TCP listener. Accepts inbound connections and hands each one off
 * to a callback as a RemoteClientConnection. This is the socket counterpart of
 * the InMemoryNetworkBridge used by singleplayer.
 */
class ServerConnection {
public:
    using ClientConnectedCallback = std::function<void(std::shared_ptr<RemoteClientConnection>)>;

    ServerConnection();
    ~ServerConnection();

    /// Bind to the given port and begin accepting clients in the background.
    /// Returns the actual port bound (useful when port == 0 for an ephemeral
    /// port), or -1 on failure.
    int start(int port, ClientConnectedCallback callback);

    /// Stop listening and close all accepted clients.
    void stop();

    bool isListening() const { return listening_; }

private:
    void acceptThread();

    Socket listenSocket_ = kInvalidSocket;
    std::atomic<bool> listening_{false};
    std::atomic<bool> stopping_{false};
    std::thread acceptThread_;
    ClientConnectedCallback callback_;
    std::mutex clientsMutex_;
    std::vector<std::shared_ptr<RemoteClientConnection>> clients_;
};

} // namespace network
