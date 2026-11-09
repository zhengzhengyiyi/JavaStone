#include "network/packet/ChunkDataS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ChunkDataS2CPacket::read(PacketByteBuf& buf) {
    chunkX = buf.readInt();
    chunkZ = buf.readInt();
    isFullChunk = buf.readBoolean();

    // Block palette (simplified C++<->C++ wire format): count + uint16 array.
    const std::int32_t blockCount = buf.readVarInt();
    if (blockCount < 0 || blockCount > 16 * 16 * 256) {
        throw std::runtime_error("ChunkDataS2CPacket: invalid block count");
    }
    blocks.resize(static_cast<std::size_t>(blockCount));
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        blocks[i] = buf.readUnsignedShort();
    }

    // Biomes: count + uint8 array.
    const std::int32_t biomeCount = buf.readVarInt();
    if (biomeCount < 0 || biomeCount > 16 * 16) {
        throw std::runtime_error("ChunkDataS2CPacket: invalid biome count");
    }
    biomes.resize(static_cast<std::size_t>(biomeCount));
    if (biomeCount > 0) {
        buf.readBytes(biomes.data(), static_cast<std::size_t>(biomeCount));
    }

    // Optional opaque payload (kept for compatibility, usually empty).
    const std::int32_t dataSize = buf.readVarInt();
    if (dataSize < 0 || dataSize > 0x200000) {
        throw std::runtime_error("ChunkDataS2CPacket: invalid data size");
    }
    data.resize(static_cast<std::size_t>(dataSize));
    if (dataSize > 0) {
        buf.readBytes(data.data(), static_cast<std::size_t>(dataSize));
    }
    dimension = buf.readUnsignedByte();
}

void ChunkDataS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(chunkX);
    buf.writeInt(chunkZ);
    buf.writeBoolean(isFullChunk);

    buf.writeVarInt(static_cast<std::int32_t>(blocks.size()));
    for (std::uint16_t block : blocks) {
        buf.writeUnsignedShort(block);
    }

    buf.writeVarInt(static_cast<std::int32_t>(biomes.size()));
    if (!biomes.empty()) {
        buf.writeBytes(biomes.data(), biomes.size());
    }

    buf.writeVarInt(static_cast<std::int32_t>(data.size()));
    if (!data.empty()) {
        buf.writeBytes(data.data(), data.size());
    }
    buf.writeUnsignedByte(dimension);
}

} // namespace network::packet::s2c::play
