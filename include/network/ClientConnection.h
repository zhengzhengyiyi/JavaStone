#pragma once

#include "network/NetworkConnection.h"

#include <memory>
#include <string>
#include <thread>
#include <atomic>

namespace network {

/**
 * Client connection to a server
 * Mirrors net.minecraft.network.ClientConnection
 * Handles TCP socket connection to remote servers
 */
class ClientConnection {
public:
    using ConnectCallback = std::function<void(bool success, const std::string& error)>;
    using DisconnectCallback = std::function<void(const std::string& reason)>;

    ClientConnection();
    ~ClientConnection();

    /**
     * Connect to a remote server
     * In Java: connect(InetAddress address, int port, boolean shouldSkipPingCheck)
     */
    void connect(const std::string& address, int port, ConnectCallback callback);

    /**
     * Disconnect from the server
     * In Java: disconnect(Text reason)
     */
    void disconnect(const std::string& reason = "");

    /**
     * Send a packet to the server
     * In Java: send(Packet<?> packet)
     */
    void send(const Packet& packet);

    /**
     * Check if the connection is active
     * In Java: isOpen()
     */
    bool isOpen() const { return connected_; }

    /**
     * Set disconnect callback
     */
    void setDisconnectCallback(DisconnectCallback callback);

    /**
     * Get the underlying network connection
     */
    NetworkConnection& getNetworkConnection() { return networkConnection_; }

private:
    void connectionThread(const std::string& address, int port, ConnectCallback callback);
    void receiveThread();

    NetworkConnection networkConnection_;
    std::thread connectionThread_;
    std::thread receiveThread_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> shouldDisconnect_{false};
    int socket_ = -1;
    DisconnectCallback disconnectCallback_;
};

} // namespace network
