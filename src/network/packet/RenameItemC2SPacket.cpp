#include "network/packet/RenameItemC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void RenameItemC2SPacket::read(PacketByteBuf& buf) {
    itemName = buf.readString(32767);
}

void RenameItemC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeString(itemName, 32767);
}

void SelectVillagerTradeC2SPacket::read(PacketByteBuf& buf) {
    tradeId = buf.readVarInt();
}

void SelectVillagerTradeC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(tradeId);
}

void UpdateBeaconC2SPacket::read(PacketByteBuf& buf) {
    primaryEffectId = buf.readVarInt();
    secondaryEffectId = buf.readVarInt();
}

void UpdateBeaconC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(primaryEffectId);
    buf.writeVarInt(secondaryEffectId);
}

} // namespace network::packet::c2s::play
