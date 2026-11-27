#include "network/packet/VehicleMoveC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void VehicleMoveC2SPacket::read(PacketByteBuf& buf) {
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    yaw = buf.readFloat();
    pitch = buf.readFloat();
}

void VehicleMoveC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeFloat(yaw);
    buf.writeFloat(pitch);
}

void BoatPaddleStateC2SPacket::read(PacketByteBuf& buf) {
    leftPaddling = buf.readBoolean();
    rightPaddling = buf.readBoolean();
}

void BoatPaddleStateC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeBoolean(leftPaddling);
    buf.writeBoolean(rightPaddling);
}

} // namespace network::packet::c2s::play
