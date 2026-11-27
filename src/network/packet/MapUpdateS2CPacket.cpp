#include "network/packet/MapUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void MapUpdateS2CPacket::read(PacketByteBuf& buf) {
    mapId = buf.readVarInt();
    scale = buf.readByte();
    showIcons = buf.readBoolean();
    locked = buf.readBoolean();
    const int iconCount = buf.readVarInt();
    for (int i = 0; i < iconCount; ++i) {
        buf.readUnsignedByte();              // MapIcon.Type ordinal
        buf.readByte();                      // x
        buf.readByte();                      // z
        buf.readByte();                      // rotation & 0xF
        if (buf.readBoolean()) {
            buf.readString(32767);           // icon text (chat component)
        }
    }
    width = buf.readUnsignedByte();
    if (width > 0) {
        height = buf.readUnsignedByte();
        startX = buf.readUnsignedByte();
        startZ = buf.readUnsignedByte();
        const int length = buf.readVarInt();
        colors.resize(static_cast<std::size_t>(length));
        if (length > 0) buf.readBytes(colors.data(), static_cast<std::size_t>(length));
    }
}

void MapUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(mapId);
    buf.writeByte(scale);
    buf.writeBoolean(showIcons);
    buf.writeBoolean(locked);
    buf.writeVarInt(0); // icons are not retained
    buf.writeByte(width);
    if (width > 0) {
        buf.writeByte(height);
        buf.writeByte(startX);
        buf.writeByte(startZ);
        buf.writeVarInt(static_cast<std::int32_t>(colors.size()));
        if (!colors.empty()) buf.writeBytes(colors.data(), colors.size());
    }
}

} // namespace network::packet::s2c::play
