#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

#include <string>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Open Chest packet (server to client)
 * Private extension: opens the chest GUI and fills its slots.
 * For Java containers `containerSlots` is the container-side slot count
 * (window slots 0..containerSlots-1); `syncId` is the Java window id used
 * for click/confirm packets.
 */
class OpenChestS2CPacket : public Packet {
public:
    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    int syncId = 0;
    int containerSlots = 27;
    // Registry.CONTAINER id (1.14.4) — lets the client pick the right screen
    // (furnace family, crafting table) instead of always opening a chest.
    int containerType = -1;
    std::string title;
    // Container contents, index 0 = top-left (size == containerSlots).
    std::vector<inventory::ItemStack> items;

    int getId() const override { return 0x81; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
