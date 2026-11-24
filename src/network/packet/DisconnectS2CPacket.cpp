#include "network/packet/DisconnectS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet {

void DisconnectS2CPacket::read(PacketByteBuf& buf) {
    reason = buf.readString(262144);
}

void DisconnectS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(reason, 262144);
}

} // namespace network::packet
