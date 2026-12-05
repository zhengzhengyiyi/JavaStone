#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void OpenWrittenBookS2CPacket::read(PacketByteBuf& buf) {
    hand = buf.readVarInt();
}

void OpenWrittenBookS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(hand);
}

} // namespace network::packet::s2c::play
