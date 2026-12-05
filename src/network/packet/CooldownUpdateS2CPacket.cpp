#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CooldownUpdateS2CPacket::read(PacketByteBuf& buf) {
    itemId = buf.readVarInt();
    cooldown = buf.readVarInt();
}

void CooldownUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(itemId);
    buf.writeVarInt(cooldown);
}

} // namespace network::packet::s2c::play
