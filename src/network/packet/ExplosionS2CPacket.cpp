#include "network/packet/ExplosionS2CPacket.h"
#include "network/PacketByteBuf.h"

#include <vector>

namespace network::packet::s2c::play {

void ExplosionS2CPacket::read(PacketByteBuf& buf) {
    x = buf.readFloat();
    y = buf.readFloat();
    z = buf.readFloat();
    radius = buf.readFloat();
    const std::int32_t count = buf.readInt();
    // Affected blocks are (x,y,z) byte offsets from floor(explosion pos);
    // we don't simulate block destruction, just consume the entries.
    if (count > 0) {
        std::vector<std::uint8_t> scratch(static_cast<std::size_t>(count) * 3);
        buf.readBytes(scratch.data(), scratch.size());
    }
    playerVelocityX = buf.readFloat();
    playerVelocityY = buf.readFloat();
    playerVelocityZ = buf.readFloat();
}

void ExplosionS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeFloat(x);
    buf.writeFloat(y);
    buf.writeFloat(z);
    buf.writeFloat(radius);
    buf.writeInt(0);
    buf.writeFloat(playerVelocityX);
    buf.writeFloat(playerVelocityY);
    buf.writeFloat(playerVelocityZ);
}

} // namespace network::packet::s2c::play
