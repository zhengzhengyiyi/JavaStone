#include "network/packet/s2c/play/ParticleS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

namespace {

// Vanilla ParticleTypes registration order (net.minecraft.particle
// .ParticleTypes, 1.16.1 — 72 entries). Indices that carry parameters:
//   3  block         -> varint block state id
//   14 dust          -> 4 floats (r, g, b, scale)
//   23 falling_dust  -> varint block state id
//   34 item          -> varint item id + byte count (NBT ignored: only
//                       the icon matters for the particle visual).
bool hasBlockStateParam(std::int32_t type) {
    return type == 3 || type == 23;
}

} // namespace

void ParticleS2CPacket::read(PacketByteBuf& buf) {
    particleType = buf.readInt();
    longDistance = buf.readBoolean();
    x = buf.readFloat();
    y = buf.readFloat();
    z = buf.readFloat();
    offsetX = buf.readFloat();
    offsetY = buf.readFloat();
    offsetZ = buf.readFloat();
    speed = buf.readFloat();
    count = buf.readInt();
    if (hasBlockStateParam(particleType)) {
        params.blockStateId = buf.readVarInt();
    } else if (particleType == 14) {
        params.dustR = buf.readFloat();
        params.dustG = buf.readFloat();
        params.dustB = buf.readFloat();
        params.dustScale = buf.readFloat();
    } else if (particleType == 34) {
        params.itemId = buf.readVarInt();
        params.itemCount = buf.readUnsignedByte();
    }
}

void ParticleS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(particleType);
    buf.writeBoolean(longDistance);
    buf.writeFloat(x);
    buf.writeFloat(y);
    buf.writeFloat(z);
    buf.writeFloat(offsetX);
    buf.writeFloat(offsetY);
    buf.writeFloat(offsetZ);
    buf.writeFloat(speed);
    buf.writeInt(count);
    if (hasBlockStateParam(particleType)) {
        buf.writeVarInt(params.blockStateId);
    } else if (particleType == 14) {
        buf.writeFloat(params.dustR);
        buf.writeFloat(params.dustG);
        buf.writeFloat(params.dustB);
        buf.writeFloat(params.dustScale);
    } else if (particleType == 34) {
        buf.writeVarInt(params.itemId);
        buf.writeUnsignedByte(static_cast<std::uint8_t>(params.itemCount));
    }
}

} // namespace network::packet::s2c::play
