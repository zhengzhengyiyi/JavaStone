#include "network/packet/ChatMessageS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ChatMessageS2CPacket::read(PacketByteBuf& buf) {
    message = buf.readString(262144);
    type = buf.readByte();
    if (buf.readableBytes() > 0) componentJson = buf.readString(262144);
}

void ChatMessageS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(message, 262144);
    buf.writeByte(type);
    if (!componentJson.empty()) buf.writeString(componentJson, 262144);
}

} // namespace network::packet::s2c::play
