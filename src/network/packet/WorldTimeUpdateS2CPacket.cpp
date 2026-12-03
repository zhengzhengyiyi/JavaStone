#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void WorldTimeUpdateS2CPacket::read(PacketByteBuf& buf) {
    time = buf.readLong();
    timeOfDay = buf.readLong();
}

void WorldTimeUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeLong(time);
    buf.writeLong(timeOfDay);
}

} // namespace network::packet::s2c::play
