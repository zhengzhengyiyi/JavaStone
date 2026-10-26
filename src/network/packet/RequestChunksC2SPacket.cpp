#include "network/packet/RequestChunksC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void RequestChunksC2SPacket::read(PacketByteBuf& buf) {
    x = buf.readDouble();
    z = buf.readDouble();
    viewDistance = buf.readVarInt();
}

void RequestChunksC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeDouble(x);
    buf.writeDouble(z);
    buf.writeVarInt(viewDistance);
}

}