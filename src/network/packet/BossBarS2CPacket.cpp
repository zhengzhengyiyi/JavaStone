#include "network/packet/BossBarS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void BossBarS2CPacket::read(PacketByteBuf& buf) {
    uuid = buf.readLong();
    action = buf.readUnsignedByte();
    switch (action) {
        case ADD:
            title = buf.readString();
            health = buf.readFloat();
            color = buf.readUnsignedByte();
            style = buf.readUnsignedByte();
            flags = buf.readUnsignedByte();
            break;
        case UPDATE_PROGRESS:
            health = buf.readFloat();
            break;
        case UPDATE_NAME:
            title = buf.readString();
            break;
        case UPDATE_COLOR:
            color = buf.readUnsignedByte();
            break;
        case UPDATE_STYLE:
            style = buf.readUnsignedByte();
            break;
        case UPDATE_PROPERTIES:
            flags = buf.readUnsignedByte();
            break;
        default:
            break;
    }
}

void BossBarS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeLong(uuid);
    buf.writeByte(static_cast<std::int8_t>(action));
    switch (action) {
        case ADD:
            buf.writeString(title);
            buf.writeFloat(health);
            buf.writeByte(static_cast<std::int8_t>(color));
            buf.writeByte(static_cast<std::int8_t>(style));
            buf.writeByte(static_cast<std::int8_t>(flags));
            break;
        case UPDATE_PROGRESS:
            buf.writeFloat(health);
            break;
        case UPDATE_NAME:
            buf.writeString(title);
            break;
        case UPDATE_COLOR:
            buf.writeByte(static_cast<std::int8_t>(color));
            break;
        case UPDATE_STYLE:
            buf.writeByte(static_cast<std::int8_t>(style));
            break;
        case UPDATE_PROPERTIES:
            buf.writeByte(static_cast<std::int8_t>(flags));
            break;
        default:
            break;
    }
}

} // namespace network::packet::s2c::play
