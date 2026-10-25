#include "network/IntegratedServerSession.h"

#include "network/PacketByteBuf.h"
#include "network/Packets.h"
#include "world/ChunkSerializer.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace network {
namespace {

#if defined(_WIN32)
using Socket = SOCKET;
constexpr Socket INVALID_SOCKET_VALUE = INVALID_SOCKET;
void closeSocket(Socket socket) { if (socket != INVALID_SOCKET_VALUE) closesocket(socket); }
#else
using Socket = int;
constexpr Socket INVALID_SOCKET_VALUE = -1;
void closeSocket(Socket socket) { if (socket != INVALID_SOCKET_VALUE) close(socket); }
#endif

bool sendAll(Socket socket, const std::uint8_t* data, std::size_t length) {
    std::size_t sent = 0;
    while (sent < length) {
#if defined(_WIN32)
        const int result = send(socket, reinterpret_cast<const char*>(data + sent),
                                static_cast<int>(length - sent), 0);
#else
        const ssize_t result = send(socket, data + sent, length - sent, 0);
#endif
        if (result <= 0) return false;
        sent += static_cast<std::size_t>(result);
    }
    return true;
}

bool receiveAll(Socket socket, std::uint8_t* data, std::size_t length) {
    std::size_t received = 0;
    while (received < length) {
#if defined(_WIN32)
        const int result = recv(socket, reinterpret_cast<char*>(data + received),
                                static_cast<int>(length - received), 0);
#else
        const ssize_t result = recv(socket, data + received, length - received, 0);
#endif
        if (result <= 0) return false;
        received += static_cast<std::size_t>(result);
    }
    return true;
}

bool sendPacket(Socket socket, const Packet& packet) {
    PacketByteBuf body;
    body.writeVarInt(packet.getId());
    packet.write(body);

    PacketByteBuf frame;
    frame.writeVarInt(static_cast<std::int32_t>(body.writerIndex()));
    frame.writeBytes(body.getData().data(), body.writerIndex());
    return sendAll(socket, frame.getData().data(), frame.writerIndex());
}

bool receivePacket(Socket socket, PacketByteBuf& packet) {
    std::uint32_t frameLength = 0;
    int shift = 0;
    for (int count = 0; count < 5; ++count) {
        std::uint8_t byte = 0;
        if (!receiveAll(socket, &byte, 1)) return false;
        frameLength |= static_cast<std::uint32_t>(byte & 0x7f) << shift;
        if ((byte & 0x80) == 0) break;
        shift += 7;
        if (count == 4) return false;
    }
    if (frameLength == 0 || frameLength > 16 * 1024 * 1024) return false;

    std::vector<std::uint8_t> data(frameLength);
    if (!receiveAll(socket, data.data(), data.size())) return false;
    packet = PacketByteBuf(std::move(data));
    return true;
}

bool consumePacketId(PacketByteBuf& packet, int expectedId) {
    return packet.readVarInt() == expectedId;
}

}

bool IntegratedServerSession::establish(const std::string& playerName, std::int32_t entityId, std::int32_t gameMode,
                                        std::int64_t worldSeed, double playerX, double playerY, double playerZ,
                                        int renderDistance,
                                        WorldSnapshot& snapshot, std::string& error) {
#if defined(_WIN32)
    WSADATA winsockData{};
    if (WSAStartup(MAKEWORD(2, 2), &winsockData) != 0) {
        error = "Winsock initialization failed";
        return false;
    }
#endif

    bool connected = false;
    Socket listener = INVALID_SOCKET_VALUE;
    Socket client = INVALID_SOCKET_VALUE;
    std::thread serverThread;

    do {
        listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listener == INVALID_SOCKET_VALUE) {
            error = "Could not create integrated-server socket";
            break;
        }

        int reuseAddress = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR,
#if defined(_WIN32)
                   reinterpret_cast<const char*>(&reuseAddress),
#else
                   &reuseAddress,
#endif
                   sizeof(reuseAddress));

        sockaddr_in serverAddress{};
        serverAddress.sin_family = AF_INET;
        serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        serverAddress.sin_port = 0;
        if (bind(listener, reinterpret_cast<sockaddr*>(&serverAddress), sizeof(serverAddress)) != 0 ||
            listen(listener, 1) != 0) {
            error = "Could not bind integrated server to localhost";
            break;
        }

#if defined(_WIN32)
        int addressLength = sizeof(serverAddress);
#else
        socklen_t addressLength = sizeof(serverAddress);
#endif
        if (getsockname(listener, reinterpret_cast<sockaddr*>(&serverAddress), &addressLength) != 0) {
            error = "Could not determine integrated-server port";
            break;
        }

        client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (client == INVALID_SOCKET_VALUE ||
            connect(client, reinterpret_cast<sockaddr*>(&serverAddress), sizeof(serverAddress)) != 0) {
            error = "Client could not connect to the integrated server on localhost";
            break;
        }

        std::string serverError;
        serverThread = std::thread([&] {
            Socket peer = accept(listener, nullptr, nullptr);
            if (peer == INVALID_SOCKET_VALUE) {
                serverError = "Integrated server failed to accept the local client";
                return;
            }

            try {
                PacketByteBuf packet;
                if (!receivePacket(peer, packet) || !consumePacketId(packet, 0)) {
                    serverError = "Integrated server received an invalid handshake packet";
                } else {
                    HandshakePacket handshake;
                    handshake.read(packet);
                    if (handshake.protocolVersion != 1 || handshake.nextState != NetworkState::LOGIN) {
                        serverError = "Integrated server rejected the handshake";
                    }
                }

                if (serverError.empty() && (!receivePacket(peer, packet) || !consumePacketId(packet, 0))) {
                    serverError = "Integrated server received an invalid login packet";
                }
                LoginHelloPacket hello;
                if (serverError.empty()) {
                    hello.read(packet);
                    if (hello.playerName.empty()) serverError = "Player name cannot be empty";
                }

                PlayerPositionPacket playerPosition;
                if (serverError.empty() && (!receivePacket(peer, packet) || !consumePacketId(packet, 1))) {
                    serverError = "Integrated server received an invalid player-position packet";
                }
                if (serverError.empty()) {
                    playerPosition.read(packet);
                }

                if (serverError.empty()) {
                    LoginSuccessPacket login;
                    login.playerId = "local-player";
                    login.playerName = hello.playerName;
                    GameJoinPacket join;
                    join.entityId = playerPosition.entityId;
                    join.gameMode = gameMode;
                    join.worldSeed = worldSeed;
                    ChunkDataPacket chunkData;
                    const int radius = std::clamp(playerPosition.viewDistance, 2, 16);
                    const int playerBlockX = static_cast<int>(std::floor(playerPosition.x));
                    const int playerBlockZ = static_cast<int>(std::floor(playerPosition.z));
                    const int chunkX = playerBlockX >= 0 ? playerBlockX / 16 : (playerBlockX - 15) / 16;
                    const int chunkZ = playerBlockZ >= 0 ? playerBlockZ / 16 : (playerBlockZ - 15) / 16;
                    chunkData.snapshot.originX = (chunkX - radius) * 16;
                    chunkData.snapshot.originZ = (chunkZ - radius) * 16;
                    chunkData.snapshot.minY = 0;
                    chunkData.snapshot.width = (radius * 2 + 1) * 16;
                    chunkData.snapshot.depth = (radius * 2 + 1) * 16;
                    chunkData.snapshot.height = 256;
                    chunkData.snapshot.blocks = world::ChunkSerializer::generateBlockVolume(
                        worldSeed, chunkData.snapshot.originX, chunkData.snapshot.originZ,
                        chunkData.snapshot.width, chunkData.snapshot.depth,
                        chunkData.snapshot.minY, chunkData.snapshot.height);
                    chunkData.snapshot.biomes = world::ChunkSerializer::generateBiomeMap(
                        worldSeed, chunkData.snapshot.originX, chunkData.snapshot.originZ,
                        chunkData.snapshot.width, chunkData.snapshot.depth);
                    if (!sendPacket(peer, login) || !sendPacket(peer, join) || !sendPacket(peer, chunkData)) {
                        serverError = "Integrated server could not send the join response";
                    }
                }
            } catch (const std::exception& exception) {
                serverError = exception.what();
            }
            closeSocket(peer);
        });

        HandshakePacket handshake;
        handshake.port = ntohs(serverAddress.sin_port);
        LoginHelloPacket hello;
        hello.playerName = playerName;
        PlayerPositionPacket playerPosition;
        playerPosition.entityId = entityId;
        playerPosition.x = playerX;
        playerPosition.y = playerY;
        playerPosition.z = playerZ;
        playerPosition.viewDistance = std::clamp(renderDistance, 2, 32);
        if (!sendPacket(client, handshake) || !sendPacket(client, hello) || !sendPacket(client, playerPosition)) {
            error = "Client could not send login packets to the integrated server";
            break;
        }

        PacketByteBuf response;
        if (!receivePacket(client, response) || !consumePacketId(response, 2)) {
            error = "Client received an invalid login response";
            break;
        }
        LoginSuccessPacket login;
        login.read(response);
        if (login.playerName != playerName) {
            error = "Integrated server returned a different player name";
            break;
        }

        if (!receivePacket(client, response) || !consumePacketId(response, 0)) {
            error = "Client received an invalid world-join response";
            break;
        }
        GameJoinPacket join;
        join.read(response);
        connected = join.entityId == entityId && join.gameMode == gameMode && join.worldSeed == worldSeed;
        if (!connected) error = "Integrated server returned mismatched world data";

        if (connected && (!receivePacket(client, response) || !consumePacketId(response, 1))) {
            connected = false;
            error = "Client received an invalid chunk-data response";
        }
        if (connected) {
            ChunkDataPacket chunkData;
            chunkData.read(response);
            snapshot = std::move(chunkData.snapshot);
            connected = snapshot.isValid();
            if (!connected) error = "Integrated server returned an invalid terrain snapshot";
        }
    } while (false);

    closeSocket(client);
    closeSocket(listener);
    if (serverThread.joinable()) serverThread.join();
#if defined(_WIN32)
    WSACleanup();
#endif

    if (connected && error.empty()) return true;
    if (error.empty()) error = "Integrated server session failed";
    return false;
}

}