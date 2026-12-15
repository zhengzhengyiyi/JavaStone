#include "network/packet/UpdatePlayerAbilitiesC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void UpdatePlayerAbilitiesC2SPacket::read(PacketByteBuf& buf) {
    // Java UpdatePlayerAbilitiesC2SPacket.read: a single flags byte whose
    // bit 1 (value 2) is the flying flag — nothing else is on the wire.
    const std::int8_t flags = buf.readByte();
    invulnerable = (flags & 1) != 0;
    flying = (flags & 2) != 0;
    allowFlying = (flags & 4) != 0;
    creativeMode = (flags & 8) != 0;
}

void UpdatePlayerAbilitiesC2SPacket::write(PacketByteBuf& buf) const {
    // Java write: only the flying flag (bit 1) is serialized.
    std::int8_t flags = 0;
    if (flying) flags |= 2;
    buf.writeByte(flags);
}

} // namespace network::packet::c2s::play
