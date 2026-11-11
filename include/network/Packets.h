#pragma once

#include "network/NetworkState.h"
#include "network/Packet.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace network {

struct WorldSnapshot {
    std::int32_t originX = 0;
    std::int32_t originZ = 0;
    std::int32_t minY = 0;
    std::int32_t width = 0;
    std::int32_t depth = 0;
    std::int32_t height = 0;
    std::vector<std::uint16_t> blocks;
    // Mesh builds read `blocks` on worker threads while the client applies
    // block/chunk updates on the main thread; guard the array so a mesh can
    // never capture torn data (which showed up as faces missing until the
    // chunk happened to be rebuilt). Shared so copies of the snapshot keep
    // guarding the same underlying block data.
    std::shared_ptr<std::mutex> blocksMutex = std::make_shared<std::mutex>();
    std::vector<std::uint8_t> biomes;
    std::vector<std::uint8_t> loadedChunks;
    std::uint64_t revision = 0;

    bool isValid() const {
        return width > 0 && depth > 0 && height > 0 &&
               blocks.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(depth) *
                                    static_cast<std::size_t>(height) &&
                             (biomes.empty() || biomes.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(depth)) &&
                             (loadedChunks.empty() ||
                                (width % 16 == 0 && depth % 16 == 0 &&
                                 loadedChunks.size() == static_cast<std::size_t>(width / 16) * (depth / 16)));
    }

    std::uint16_t getBlock(int x, int y, int z) const {
        if (x < 0 || x >= width || y < minY || y >= minY + height || z < 0 || z >= depth) return 0;
        const std::size_t index = (static_cast<std::size_t>(y - minY) * depth + z) * width + x;
        return blocks[index];
    }
};

class HandshakePacket final : public Packet {
public:
    std::int32_t protocolVersion = 1;
    std::string address = "127.0.0.1";
    std::uint16_t port = 0;
    NetworkState nextState = NetworkState::LOGIN;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0; }
};

class LoginHelloPacket final : public Packet {
public:
    std::string playerName;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0; }
};

class PlayerPositionPacket final : public Packet {
public:
    std::int32_t entityId = 1;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    std::int32_t viewDistance = 2;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 1; }
};

class LoginSuccessPacket final : public Packet {
public:
    std::string playerId;
    std::string playerName;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 2; }
};

class GameJoinPacket final : public Packet {
public:
    std::int32_t entityId = 1;
    std::int32_t gameMode = 0;
    std::int64_t worldSeed = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0; }
};

class ChunkDataPacket final : public Packet {
public:
    WorldSnapshot snapshot;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 1; }
};

}