#include "network/ClientConnection.h"
#include "network/Packet.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <cstring>
#include <iostream>

namespace network {

ClientConnection::ClientConnection() {
}

ClientConnection::~ClientConnection() {
    disconnect();
}

void ClientConnection::connect(const std::string& address, int port, ConnectCallback callback) {
    if (connected_) {
        if (callback) callback(false, "Already connected");
        return;
    }

    // Start connection in background thread
    connectionThread_ = std::thread(&ClientConnection::connectionThread, this, address, port, callback);
}

void ClientConnection::connectionThread(const std::string& address, int port, ConnectCallback callback) {
    // Resolve hostname to IP address
    addrinfo hints, *result;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET; // IPv4
    hints.ai_socktype = SOCK_STREAM;

    int resolveResult = getaddrinfo(address.c_str(), std::to_string(port).c_str(), &hints, &result);
    if (resolveResult != 0) {
        if (callback) callback(false, "Failed to resolve address: " + std::string(gai_strerror(resolveResult)));
        return;
    }

    // Create socket
    socket_ = ::socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (socket_ < 0) {
        freeaddrinfo(result);
        if (callback) callback(false, "Failed to create socket");
        return;
    }

    // Connect to server
    if (::connect(socket_, result->ai_addr, result->ai_addrlen) < 0) {
        close(socket_);
        socket_ = -1;
        freeaddrinfo(result);
        if (callback) callback(false, "Connection failed");
        return;
    }

    freeaddrinfo(result);

    connected_ = true;

    // Start receive thread
    receiveThread_ = std::thread(&ClientConnection::receiveThread, this);

    if (callback) callback(true, "");
}

void ClientConnection::receiveThread() {
    std::vector<std::uint8_t> buffer(4096);

    while (connected_ && !shouldDisconnect_) {
        ssize_t bytesRead = recv(socket_, buffer.data(), buffer.size(), 0);

        if (bytesRead <= 0) {
            // Connection closed or error
            break;
        }

        // Pass data to network connection for processing
        std::vector<std::uint8_t> data(buffer.begin(), buffer.begin() + bytesRead);
        networkConnection_.processData(data);
    }

    if (disconnectCallback_) {
        disconnectCallback_("Connection closed");
    }
}

void ClientConnection::disconnect(const std::string& reason) {
    if (!connected_) return;

    shouldDisconnect_ = true;
    connected_ = false;

    if (socket_ >= 0) {
        close(socket_);
        socket_ = -1;
    }

    if (connectionThread_.joinable()) {
        connectionThread_.join();
    }

    if (receiveThread_.joinable()) {
        receiveThread_.join();
    }
}

void ClientConnection::send(const Packet& packet) {
    if (!connected_ || socket_ < 0) return;

    // Encode packet using network connection
    std::vector<std::uint8_t> data;
    networkConnection_.sendPacket(packet);

    // TODO: Actually send the encoded data over the socket
    // This requires NetworkConnection to expose the encoded bytes
}

void ClientConnection::setDisconnectCallback(DisconnectCallback callback) {
    disconnectCallback_ = std::move(callback);
}

} // namespace network
