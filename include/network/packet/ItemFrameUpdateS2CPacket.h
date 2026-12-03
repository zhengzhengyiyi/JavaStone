#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

/**
 * Item Frame Update packet (server to client)
 * Private C++ extension carrying the ItemFrameEntity tracked data decoded
 * from Java's EntityTrackerUpdateS2CPacket: the held item stack (tracked
 * data id 7, ITEM_STACK serializer) and the item rotation (id 8, INTEGER).
 */
class ItemFrameUpdateS2CPacket : public Packet {
public:
    int entityId = 0;
    int itemId = 0;   // 0 = empty frame
    int count = 0;
    int mapId = -1;   // filled_map's map id (-1 = none)
    int rotation = 0; // 0-7, 45° steps

    int getId() const override { return 0x4A; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
