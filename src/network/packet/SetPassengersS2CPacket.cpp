#include "network/packet/SetPassengersS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void SetPassengersS2CPacket::read(PacketByteBuf& buf) {
    vehicleId = buf.readInt();
    const int count = buf.readVarInt();
    passengerIds.clear();
    passengerIds.reserve(static_cast<std::size_t>(std::max(0, count)));
    for (int i = 0; i < count; ++i) passengerIds.push_back(buf.readInt());
}

void SetPassengersS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(vehicleId);
    buf.writeVarInt(static_cast<std::int32_t>(passengerIds.size()));
    for (const std::int32_t id : passengerIds) buf.writeInt(id);
}

} // namespace network::packet::s2c::play
