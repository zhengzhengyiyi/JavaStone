#include "network/packet/ChatMessageC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void ChatMessageC2SPacket::read(PacketByteBuf& buf) {
    chatMessage = buf.readString(256);
}

void ChatMessageC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeString(chatMessage, 256);
}

} // namespace network::packet::c2s::play
