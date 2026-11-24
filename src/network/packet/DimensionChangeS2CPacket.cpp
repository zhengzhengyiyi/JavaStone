#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void DimensionChangeS2CPacket::read(PacketByteBuf& buf) {
    dimension = buf.readString(128);
    gameMode = buf.readableBytes() > 0 ? buf.readByte() : -1;
}

void DimensionChangeS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(dimension, 128);
    buf.writeByte(static_cast<std::int8_t>(gameMode));
}

} // namespace network::packet::s2c::play
