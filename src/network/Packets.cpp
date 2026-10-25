#include "network/Packets.h"

#include "network/PacketByteBuf.h"

#include <stdexcept>

namespace network {
namespace {

constexpr std::uint32_t BLOCK_ID_BITS = 10;
constexpr std::uint32_t BLOCK_ID_MASK = (1u << BLOCK_ID_BITS) - 1u;

std::vector<std::uint8_t> packBlockIds(const std::vector<std::uint16_t>& blocks) {
    std::vector<std::uint8_t> packed;
    packed.reserve((blocks.size() * BLOCK_ID_BITS + 7) / 8);
    std::uint32_t accumulator = 0;
    std::uint32_t bitsInAccumulator = 0;
    for (const std::uint16_t block : blocks) {
        if (block > BLOCK_ID_MASK) throw std::runtime_error("Block ID exceeds packed network range");
        accumulator |= static_cast<std::uint32_t>(block) << bitsInAccumulator;
        bitsInAccumulator += BLOCK_ID_BITS;
        while (bitsInAccumulator >= 8) {
            packed.push_back(static_cast<std::uint8_t>(accumulator & 0xff));
            accumulator >>= 8;
            bitsInAccumulator -= 8;
        }
    }
    if (bitsInAccumulator != 0) packed.push_back(static_cast<std::uint8_t>(accumulator & 0xff));
    return packed;
}

void unpackBlockIds(PacketByteBuf& buf, std::vector<std::uint16_t>& blocks) {
    const std::size_t packedSize = (blocks.size() * BLOCK_ID_BITS + 7) / 8;
    std::vector<std::uint8_t> packed(packedSize);
    buf.readBytes(packed.data(), packed.size());
    std::uint32_t accumulator = 0;
    std::uint32_t bitsInAccumulator = 0;
    std::size_t inputIndex = 0;
    for (std::uint16_t& block : blocks) {
        while (bitsInAccumulator < BLOCK_ID_BITS) {
            accumulator |= static_cast<std::uint32_t>(packed[inputIndex++]) << bitsInAccumulator;
            bitsInAccumulator += 8;
        }
        block = static_cast<std::uint16_t>(accumulator & BLOCK_ID_MASK);
        accumulator >>= BLOCK_ID_BITS;
        bitsInAccumulator -= BLOCK_ID_BITS;
    }
}

}

void HandshakePacket::read(PacketByteBuf& buf) {
    protocolVersion = buf.readVarInt();
    address = buf.readString(255);
    port = static_cast<std::uint16_t>(buf.readShort());
    const std::int32_t state = buf.readVarInt();
    if (state < static_cast<std::int32_t>(NetworkState::HANDSHAKING) ||
        state > static_cast<std::int32_t>(NetworkState::LOGIN)) {
        throw std::runtime_error("Invalid handshake state");
    }
    nextState = static_cast<NetworkState>(state);
}

void HandshakePacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(protocolVersion);
    buf.writeString(address);
    buf.writeShort(static_cast<std::int16_t>(port));
    buf.writeVarInt(static_cast<std::int32_t>(nextState));
}

void LoginHelloPacket::read(PacketByteBuf& buf) {
    playerName = buf.readString(16);
}

void LoginHelloPacket::write(PacketByteBuf& buf) const {
    buf.writeString(playerName);
}

void PlayerPositionPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    viewDistance = buf.readVarInt();
    if (viewDistance < 2 || viewDistance > 32) throw std::runtime_error("Invalid player view distance");
}

void PlayerPositionPacket::write(PacketByteBuf& buf) const {
    if (entityId <= 0 || viewDistance < 2 || viewDistance > 32) {
        throw std::runtime_error("Invalid player position packet");
    }
    buf.writeVarInt(entityId);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeVarInt(viewDistance);
}

void LoginSuccessPacket::read(PacketByteBuf& buf) {
    playerId = buf.readString(64);
    playerName = buf.readString(16);
}

void LoginSuccessPacket::write(PacketByteBuf& buf) const {
    buf.writeString(playerId);
    buf.writeString(playerName);
}

void GameJoinPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    gameMode = buf.readUnsignedByte();
    worldSeed = buf.readLong();
}

void GameJoinPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeUnsignedByte(static_cast<std::uint8_t>(gameMode));
    buf.writeLong(worldSeed);
}

void ChunkDataPacket::read(PacketByteBuf& buf) {
    snapshot.originX = buf.readInt();
    snapshot.originZ = buf.readInt();
    snapshot.width = buf.readUnsignedByte();
    snapshot.depth = buf.readUnsignedByte();
    snapshot.minY = buf.readShort();
    snapshot.height = buf.readShort();
    const std::size_t blockCount = static_cast<std::size_t>(snapshot.width) * snapshot.depth * snapshot.height;
    if (snapshot.width <= 0 || snapshot.depth <= 0 || snapshot.height <= 0 ||
        snapshot.width > 255 || snapshot.depth > 255 || snapshot.height > 256 || blockCount > 16 * 1024 * 1024) {
        throw std::runtime_error("Invalid chunk snapshot dimensions");
    }
    snapshot.blocks.resize(blockCount);
    unpackBlockIds(buf, snapshot.blocks);
    snapshot.biomes.resize(static_cast<std::size_t>(snapshot.width) * snapshot.depth);
    buf.readBytes(snapshot.biomes.data(), snapshot.biomes.size());
    std::uint64_t hash = 1469598103934665603ULL;
    for (const std::uint16_t block : snapshot.blocks) {
        hash = (hash ^ static_cast<std::uint8_t>(block & 0xff)) * 1099511628211ULL;
        hash = (hash ^ static_cast<std::uint8_t>(block >> 8)) * 1099511628211ULL;
    }
    for (const std::uint8_t biome : snapshot.biomes) {
        hash = (hash ^ biome) * 1099511628211ULL;
    }
    snapshot.revision = hash;
}

void ChunkDataPacket::write(PacketByteBuf& buf) const {
    if (!snapshot.isValid() || snapshot.width > 255 || snapshot.depth > 255 || snapshot.height > 256 ||
        snapshot.blocks.size() > 16 * 1024 * 1024) {
        throw std::runtime_error("Invalid chunk snapshot");
    }
    buf.writeInt(snapshot.originX);
    buf.writeInt(snapshot.originZ);
    buf.writeUnsignedByte(static_cast<std::uint8_t>(snapshot.width));
    buf.writeUnsignedByte(static_cast<std::uint8_t>(snapshot.depth));
    buf.writeShort(static_cast<std::int16_t>(snapshot.minY));
    buf.writeShort(static_cast<std::int16_t>(snapshot.height));
    const auto packedBlocks = packBlockIds(snapshot.blocks);
    buf.writeBytes(packedBlocks.data(), packedBlocks.size());
    if (snapshot.biomes.size() != static_cast<std::size_t>(snapshot.width) * snapshot.depth) {
        throw std::runtime_error("Chunk snapshot biome map has an invalid size");
    }
    buf.writeBytes(snapshot.biomes.data(), snapshot.biomes.size());
}

}