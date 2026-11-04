#include "network/packet/GameStateChangeS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void GameStateChangeS2CPacket::read(PacketByteBuf& buf) {
    reason = buf.readUnsignedByte();
    value = buf.readFloat();
}

void GameStateChangeS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(reason);
    buf.writeFloat(value);
}

} // namespace network::packet::s2c::play