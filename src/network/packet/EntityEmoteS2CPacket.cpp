#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityEmoteS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    emote = buf.readString(32);
}

void EntityEmoteS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeString(emote, 32);
}

} // namespace network::packet::s2c::play
