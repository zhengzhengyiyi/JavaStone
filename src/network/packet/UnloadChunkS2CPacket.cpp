#include "network/packet/UnloadChunkS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void UnloadChunkS2CPacket::read(PacketByteBuf& buf) {
    chunkX = buf.readInt();
    chunkZ = buf.readInt();
}

void UnloadChunkS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(chunkX);
    buf.writeInt(chunkZ);
}

} // namespace network::packet::s2c::play
