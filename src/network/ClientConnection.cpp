#include "network/ClientConnection.h"
#include "network/Packet.h"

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

    networkConnection_.setSide(NetworkSide::CLIENTBOUND);
    networkConnection_.setState(NetworkState::HANDSHAKING);
    networkConnection_.setVanillaJavaProtocol(true);

    // Start connection in background thread
    connectionThread_ = std::thread(&ClientConnection::connectionThread, this, address, port, callback);
}

void ClientConnection::connectionThread(const std::string& address, int port, ConnectCallback callback) {
    socketApiInit();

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
    if (socket_ == kInvalidSocket) {
        freeaddrinfo(result);
        if (callback) callback(false, "Failed to create socket");
        return;
    }

    // Disable Nagle's algorithm so movement packets aren't delayed.
    int noDelay = 1;
    setsockopt(socket_, IPPROTO_TCP, TCP_NODELAY,
               reinterpret_cast<const char*>(&noDelay),
               static_cast<SockLen>(sizeof(noDelay)));

    // Connect to server
    if (::connect(socket_, result->ai_addr, result->ai_addrlen) < 0) {
        sockClose(socket_);
        socket_ = kInvalidSocket;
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
    std::vector<std::uint8_t> buffer(8192);

    while (connected_ && !shouldDisconnect_) {
        const auto bytesRead = sockRecv(socket_, buffer.data(), buffer.size(), 0);

        if (bytesRead <= 0) {
            // Connection closed or error
            break;
        }

        try {
            // Pass data to network connection for framing/decoding
            networkConnection_.feed(buffer.data(), static_cast<std::size_t>(bytesRead));
        } catch (...) {
            // A malformed packet must not terminate the client.
        }
    }

    connected_ = false;
    if (disconnectCallback_) {
        disconnectCallback_("Connection closed");
    }
}

void ClientConnection::disconnect(const std::string& /*reason*/) {
    const bool wasConnected = connected_.exchange(false);
    shouldDisconnect_ = true;

    if (socket_ != kInvalidSocket) {
        // Shut down the socket to unblock a blocking recv() in the receive
        // thread, then close the descriptor.
        shutdown(socket_, SHUT_RDWR);
        sockClose(socket_);
        socket_ = kInvalidSocket;
    }

    if (receiveThread_.joinable()) {
        receiveThread_.join();
    }
    if (connectionThread_.joinable()) {
        connectionThread_.join();
    }

    if (wasConnected && disconnectCallback_) {
        disconnectCallback_("Disconnected");
    }
}

void ClientConnection::send(const Packet& packet) {
    if (!connected_ || socket_ == kInvalidSocket) return;

    const std::vector<std::uint8_t> data = networkConnection_.encodePacket(packet);
    if (data.empty()) return;

    std::lock_guard<std::mutex> lock(sendMutex_);
    std::size_t sent = 0;
    while (sent < data.size()) {
        const auto result = sockSend(socket_, data.data() + sent,
                                     data.size() - sent, 0);
        if (result <= 0) {
            connected_ = false;
            break;
        }
        sent += static_cast<std::size_t>(result);
    }
}

void ClientConnection::setDisconnectCallback(DisconnectCallback callback) {
    disconnectCallback_ = std::move(callback);
}

} // namespace network
