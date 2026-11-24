#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntitySpawnS2CPacket::read(PacketByteBuf& buf) {
    // Following Java's EntitySpawnS2CPacket
    id = buf.readVarInt();
    // uuid = buf.readUuid(); // TODO: Add UUID support
    // entityTypeId = Registry.ENTITY_TYPE.get(buf.readVarInt()); // TODO: Add registry
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    pitch = buf.readByte();
    yaw = buf.readByte();
    entityData = buf.readInt();
    dimension = buf.readVarInt();
    showBottom = buf.readByte() != 0;
    // velocity = buf.readShort(); // TODO: Add velocity
}

void EntitySpawnS2CPacket::write(PacketByteBuf& buf) const {
    // Following Java's EntitySpawnS2CPacket
    buf.writeVarInt(id);
    // buf.writeUuid(uuid); // TODO: Add UUID support
    // buf.writeVarInt(Registry.ENTITY_TYPE.getRawId(entityTypeId)); // TODO: Add registry
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeByte(pitch);
    buf.writeByte(yaw);
    buf.writeInt(entityData);
    buf.writeVarInt(dimension);
    buf.writeByte(showBottom ? 1 : 0);
    // buf.writeShort(velocity); // TODO: Add velocity
}

} // namespace network::packet::s2c::play
