#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void StatusEffectsS2CPacket::read(PacketByteBuf& buf) {
    const int count = buf.readVarInt();
    effects.clear();
    effects.reserve(static_cast<std::size_t>(std::max(0, count)));
    for (int i = 0; i < count; ++i) {
        Entry e;
        e.id = buf.readUnsignedByte();
        e.amplifier = buf.readUnsignedByte();
        e.durationTicks = buf.readInt();
        e.maxDurationTicks = buf.readInt();
        effects.push_back(e);
    }
    absorptionHearts = buf.readFloat();
    fireTicks = buf.readInt();
    useHand = buf.readByte();
    useTicksLeft = buf.readInt();
}

void StatusEffectsS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<int>(effects.size()));
    for (const Entry& e : effects) {
        buf.writeUnsignedByte(e.id);
        buf.writeUnsignedByte(e.amplifier);
        buf.writeInt(e.durationTicks);
        buf.writeInt(e.maxDurationTicks);
    }
    buf.writeFloat(absorptionHearts);
    buf.writeInt(fireTicks);
    buf.writeByte(static_cast<std::uint8_t>(useHand));
    buf.writeInt(useTicksLeft);
}

} // namespace network::packet::s2c::play
