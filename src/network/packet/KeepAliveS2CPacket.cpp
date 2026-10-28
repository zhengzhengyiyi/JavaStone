#include "network/packet/KeepAliveS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void KeepAliveS2CPacket::read(PacketByteBuf& buf) {
    // Following Java's KeepAliveS2CPacket
    id = buf.readLong();
}

void KeepAliveS2CPacket::write(PacketByteBuf& buf) const {
    // Following Java's KeepAliveS2CPacket
    buf.writeLong(id);
}

} // namespace network::packet::s2c::play
