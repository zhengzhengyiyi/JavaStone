#include "network/packet/PlayerInputC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void PlayerInputC2SPacket::read(PacketByteBuf& buf) {
    sideways = buf.readFloat();
    forward = buf.readFloat();
    const std::uint8_t flags = buf.readByte();
    jumping = (flags & 1) != 0;
    sneaking = (flags & 2) != 0;
}

void PlayerInputC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeFloat(sideways);
    buf.writeFloat(forward);
    std::uint8_t flags = 0;
    if (jumping) flags |= 1;
    if (sneaking) flags |= 2;
    buf.writeByte(static_cast<std::int8_t>(flags));
}

} // namespace network::packet::c2s::play
