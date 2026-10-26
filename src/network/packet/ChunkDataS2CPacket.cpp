#include "network/packet/ChunkDataS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ChunkDataS2CPacket::read(PacketByteBuf& buf) {
    chunkX = buf.readInt();
    chunkZ = buf.readInt();
    isFullChunk = buf.readBoolean();
    verticalStripBitmask = buf.readVarInt();

    // Skip heightmaps (NBT) for now
    std::int32_t heightmapSize = buf.readVarInt();
    buf.readerIndex(buf.readerIndex() + heightmapSize);

    // Read chunk data
    std::int32_t dataSize = buf.readVarInt();
    if (dataSize > 0x200000) {
        throw std::runtime_error("Chunk Packet trying to allocate too much memory on read.");
    }
    data.resize(dataSize);
    buf.readBytes(data.data(), dataSize);

    // Skip block entities (NBT) for now
    std::int32_t blockEntityCount = buf.readVarInt();
    for (int i = 0; i < blockEntityCount; ++i) {
        std::int32_t tagSize = buf.readVarInt();
        buf.readerIndex(buf.readerIndex() + tagSize);
    }
}

void ChunkDataS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(chunkX);
    buf.writeInt(chunkZ);
    buf.writeBoolean(isFullChunk);
    buf.writeVarInt(verticalStripBitmask);

    // Write empty heightmaps (NBT placeholder)
    buf.writeVarInt(0);

    // Write chunk data
    buf.writeVarInt(static_cast<std::int32_t>(data.size()));
    buf.writeBytes(data.data(), data.size());

    // No block entities
    buf.writeVarInt(0);
}

} // namespace network::packet::s2c::play
