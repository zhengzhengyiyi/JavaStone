#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void PlayerMoveC2SPacket::read(PacketByteBuf& buf) {
    onGround = buf.readUnsignedByte() != 0;
}

void PlayerMoveC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(onGround ? 1 : 0);
}

void PlayerMoveC2SPacket_PositionOnly::read(PacketByteBuf& buf) {
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    PlayerMoveC2SPacket::read(buf);
}

void PlayerMoveC2SPacket_PositionOnly::write(PacketByteBuf& buf) const {
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    PlayerMoveC2SPacket::write(buf);
}

void PlayerMoveC2SPacket_LookOnly::read(PacketByteBuf& buf) {
    yaw = buf.readFloat();
    pitch = buf.readFloat();
    PlayerMoveC2SPacket::read(buf);
}

void PlayerMoveC2SPacket_LookOnly::write(PacketByteBuf& buf) const {
    buf.writeFloat(yaw);
    buf.writeFloat(pitch);
    PlayerMoveC2SPacket::write(buf);
}

void PlayerMoveC2SPacket_Both::read(PacketByteBuf& buf) {
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    yaw = buf.readFloat();
    pitch = buf.readFloat();
    PlayerMoveC2SPacket::read(buf);
}

void PlayerMoveC2SPacket_Both::write(PacketByteBuf& buf) const {
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeFloat(yaw);
    buf.writeFloat(pitch);
    PlayerMoveC2SPacket::write(buf);
}

} // namespace network::packet::c2s::play
