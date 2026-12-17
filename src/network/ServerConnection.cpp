#include "network/ServerConnection.h"
#include "util/Logger.h"

#include <cstring>
#include <iostream>

namespace network {

RemoteClientConnection::RemoteClientConnection(Socket socket)
    : socket_(socket) {
    networkConnection_.setSide(NetworkSide::SERVERBOUND);
    networkConnection_.setState(NetworkState::HANDSHAKING);
}

RemoteClientConnection::~RemoteClientConnection() {
    close();
}

void RemoteClientConnection::start() {
    open_ = true;
    receiveThread_ = std::thread(&RemoteClientConnection::receiveThread, this);
}

void RemoteClientConnection::close() {
    open_ = false;
    if (socket_ != kInvalidSocket) {
        shutdown(socket_, SHUT_RDWR);
        sockClose(socket_);
        socket_ = kInvalidSocket;
    }
    if (receiveThread_.joinable()) {
        receiveThread_.join();
    }
    if (disconnectCallback_) {
        auto cb = std::move(disconnectCallback_);
        disconnectCallback_ = nullptr;
        cb();
    }
}

void RemoteClientConnection::send(const Packet& packet) {
    if (!open_ || socket_ == kInvalidSocket) return;

    const std::vector<std::uint8_t> data = networkConnection_.encodePacket(packet);
    if (data.empty()) return;

    std::lock_guard<std::mutex> lock(sendMutex_);
    std::size_t sent = 0;
    while (sent < data.size()) {
        const auto result = sockSend(socket_, data.data() + sent,
                                     data.size() - sent, 0);
        if (result <= 0) {
            open_ = false;
            break;
        }
        sent += static_cast<std::size_t>(result);
    }
}

void RemoteClientConnection::setPacketHandler(PacketHandler handler) {
    packetHandler_ = std::move(handler);
    networkConnection_.setPacketHandler([this](std::unique_ptr<Packet> packet) {
        if (packetHandler_) packetHandler_(std::move(packet));
    });
}

void RemoteClientConnection::setDisconnectCallback(DisconnectCallback callback) {
    disconnectCallback_ = std::move(callback);
}

void RemoteClientConnection::receiveThread() {
    std::vector<std::uint8_t> buffer(8192);
    while (open_) {
        const auto bytesRead = sockRecv(socket_, buffer.data(), buffer.size(), 0);
        if (bytesRead <= 0) {
            break;
        }
        try {
            networkConnection_.feed(buffer.data(), static_cast<std::size_t>(bytesRead));
        } catch (...) {
            // A malformed or unexpected packet must not take down the server.
        }
    }
    open_ = false;
}

ServerConnection::ServerConnection() = default;

ServerConnection::~ServerConnection() {
    stop();
}

int ServerConnection::start(int port, ClientConnectedCallback callback) {
    callback_ = std::move(callback);

    socketApiInit();
    listenSocket_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenSocket_ == kInvalidSocket) {
        ::util::Logger::error("Net", "ServerConnection: failed to create listen socket");
        return -1;
    }

    int reuseAddress = 1;
    setsockopt(listenSocket_, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuseAddress),
               static_cast<SockLen>(sizeof(reuseAddress)));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<std::uint16_t>(port));

    if (bind(listenSocket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        ::util::Logger::error("Net", "ServerConnection: failed to bind port " + std::to_string(port));
        sockClose(listenSocket_);
        listenSocket_ = kInvalidSocket;
        return -1;
    }

    if (listen(listenSocket_, 8) < 0) {
        ::util::Logger::error("Net", "ServerConnection: listen failed");
        sockClose(listenSocket_);
        listenSocket_ = kInvalidSocket;
        return -1;
    }

    // Report the actual bound port (useful when port == 0 was requested).
    SockLen len = sizeof(address);
    int boundPort = port;
    if (getsockname(listenSocket_, reinterpret_cast<sockaddr*>(&address), &len) == 0) {
        boundPort = ntohs(address.sin_port);
    }

    listening_ = true;
    acceptThread_ = std::thread(&ServerConnection::acceptThread, this);

    ::util::Logger::info("Net", "ServerConnection: listening on port " + std::to_string(boundPort));
    return boundPort;
}

void ServerConnection::stop() {
    stopping_ = true;
    listening_ = false;

    if (listenSocket_ != kInvalidSocket) {
        shutdown(listenSocket_, SHUT_RDWR);
        sockClose(listenSocket_);
        listenSocket_ = kInvalidSocket;
    }
    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }

    std::vector<std::shared_ptr<RemoteClientConnection>> clientsCopy;
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        clientsCopy = std::move(clients_);
    }
    for (auto& client : clientsCopy) {
        client->close();
    }
}

void ServerConnection::acceptThread() {
    while (!stopping_) {
        sockaddr_in clientAddress{};
        SockLen clientLen = sizeof(clientAddress);
        Socket clientSocket = accept(listenSocket_, reinterpret_cast<sockaddr*>(&clientAddress), &clientLen);
        if (clientSocket == kInvalidSocket) {
            if (!stopping_) {
                ::util::Logger::error("Net", "ServerConnection: accept failed");
            }
            break;
        }

        int noDelay = 1;
        setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY,
                   reinterpret_cast<const char*>(&noDelay),
                   static_cast<SockLen>(sizeof(noDelay)));

        auto remote = std::make_shared<RemoteClientConnection>(clientSocket);
        {
            std::lock_guard<std::mutex> lock(clientsMutex_);
            clients_.push_back(remote);
        }
        remote->start();

        if (callback_) callback_(remote);
    }
}

} // namespace network
