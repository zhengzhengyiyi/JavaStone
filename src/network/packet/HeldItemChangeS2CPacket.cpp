#include "network/packet/HeldItemChangeS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void HeldItemChangeS2CPacket::read(PacketByteBuf& buf) {
    slot = buf.readByte();
}

void HeldItemChangeS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(static_cast<std::int8_t>(slot));
}

} // namespace network::packet::s2c::play
