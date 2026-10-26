#include "network/packet/ChatMessageS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ChatMessageS2CPacket::read(PacketByteBuf& buf) {
    message = buf.readString(262144);
    type = buf.readByte();
}

void ChatMessageS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(message, 262144);
    buf.writeByte(type);
}

} // namespace network::packet::s2c::play
