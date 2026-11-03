#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void UpdateSelectedSlotC2SPacket::read(PacketByteBuf& buf) {
    selectedSlot = buf.readShort();
}

void UpdateSelectedSlotC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeShort(static_cast<std::int16_t>(selectedSlot));
}

} // namespace network::packet::c2s::play