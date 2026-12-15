#include "network/packet/TitleS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void TitleS2CPacket::read(PacketByteBuf& buf) {
    action = buf.readVarInt();
    if (action >= TITLE && action <= ACTIONBAR) {
        title = buf.readString(262144);
    }
    if (action == TIMES) {
        fadeInTicks = buf.readInt();
        stayTicks = buf.readInt();
        fadeOutTicks = buf.readInt();
    }
}

void TitleS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(action);
    if (action >= TITLE && action <= ACTIONBAR) {
        buf.writeString(title, 262144);
    }
    if (action == TIMES) {
        buf.writeInt(fadeInTicks);
        buf.writeInt(stayTicks);
        buf.writeInt(fadeOutTicks);
    }
}

} // namespace network::packet::s2c::play
