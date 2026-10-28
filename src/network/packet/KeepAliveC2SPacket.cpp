#include "network/packet/KeepAliveC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void KeepAliveC2SPacket::read(PacketByteBuf& buf) {
    // Following Java's KeepAliveC2SPacket
    id = buf.readLong();
}

void KeepAliveC2SPacket::write(PacketByteBuf& buf) const {
    // Following Java's KeepAliveC2SPacket
    buf.writeLong(id);
}

} // namespace network::packet::c2s::play
