#include "network/packet/EntitiesDestroyS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntitiesDestroyS2CPacket::read(PacketByteBuf& buf) {
    const int count = buf.readVarInt();
    entityIds.clear();
    entityIds.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) entityIds.push_back(buf.readVarInt());
}

void EntitiesDestroyS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<std::int32_t>(entityIds.size()));
    for (const int id : entityIds) buf.writeVarInt(id);
}

} // namespace network::packet::s2c::play
