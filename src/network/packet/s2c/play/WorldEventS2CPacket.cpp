#include "network/packet/s2c/play/WorldEventS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

namespace {

// Java BlockPos.asLong(): 26-bit x, 26-bit z, 12-bit y packed into a long.
std::int64_t packBlockPos(std::int32_t x, std::int32_t y, std::int32_t z) {
    return (static_cast<std::int64_t>(x & 0x3FFFFFF) << 38) |
           (static_cast<std::int64_t>(z & 0x3FFFFFF) << 12) |
           static_cast<std::int64_t>(y & 0xFFF);
}

void unpackBlockPos(std::int64_t packed, std::int32_t& x, std::int32_t& y,
                    std::int32_t& z) {
    x = static_cast<std::int32_t>((packed >> 38) & 0x3FFFFFF);
    if (x >= (1 << 25)) x -= (1 << 26);
    z = static_cast<std::int32_t>((packed >> 12) & 0x3FFFFFF);
    if (z >= (1 << 25)) z -= (1 << 26);
    y = static_cast<std::int32_t>(packed & 0xFFF);
    if (y >= (1 << 11)) y -= (1 << 12);
}

} // namespace

void WorldEventS2CPacket::read(PacketByteBuf& buf) {
    eventId = buf.readInt();
    unpackBlockPos(buf.readLong(), x, y, z);
    data = buf.readInt();
    global = buf.readBoolean();
}

void WorldEventS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(eventId);
    buf.writeLong(packBlockPos(x, y, z));
    buf.writeInt(data);
    buf.writeBoolean(global);
}

} // namespace network::packet::s2c::play
