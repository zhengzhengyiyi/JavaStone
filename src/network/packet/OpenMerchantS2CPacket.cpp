#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void OpenMerchantS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    title = buf.readString(256);
    level = buf.readByte();
    experience = buf.readInt();
    const int count = buf.readVarInt();
    offers.clear();
    offers.reserve(static_cast<std::size_t>(std::max(0, count)));
    for (int i = 0; i < count; ++i) {
        village::TradeOffer offer;
        offer.buy1Item = buf.readVarInt();
        offer.buy1Count = buf.readByte();
        offer.buy2Item = buf.readVarInt();
        offer.buy2Count = buf.readByte();
        offer.sellItem = buf.readVarInt();
        offer.sellCount = buf.readByte();
        offer.maxUses = buf.readByte();
        offer.experience = buf.readByte();
        offer.uses = buf.readByte();
        offers.push_back(offer);
    }
}

void OpenMerchantS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeString(title, 256);
    buf.writeByte(static_cast<std::int8_t>(level));
    buf.writeInt(experience);
    buf.writeVarInt(static_cast<std::int32_t>(offers.size()));
    for (const auto& offer : offers) {
        buf.writeVarInt(offer.buy1Item);
        buf.writeByte(static_cast<std::int8_t>(offer.buy1Count));
        buf.writeVarInt(offer.buy2Item);
        buf.writeByte(static_cast<std::int8_t>(offer.buy2Count));
        buf.writeVarInt(offer.sellItem);
        buf.writeByte(static_cast<std::int8_t>(offer.sellCount));
        buf.writeByte(static_cast<std::int8_t>(offer.maxUses));
        buf.writeByte(static_cast<std::int8_t>(offer.experience));
        buf.writeByte(static_cast<std::int8_t>(offer.uses));
    }
}

} // namespace network::packet::s2c::play
