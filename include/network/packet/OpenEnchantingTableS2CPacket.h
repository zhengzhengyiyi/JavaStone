#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::s2c::play {

// Private-protocol enchanting-table open/update: sent when the player
// right-clicks an enchanting table and resent whenever either container
// slot changes (Java EnchantingTableContainer.sendContentUpdates).
class OpenEnchantingTableS2CPacket final : public Packet {
public:
    struct Offer {
        int power = 0;    // enchantmentPower: required XP level + button tier gate
        int enchId = -1;  // displayed clue enchant (Java enchantmentId)
        int enchLevel = -1;
    };

    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    inventory::ItemStack item;   // container slot 0
    inventory::ItemStack lapis;  // container slot 1
    Offer offers[3];
    int playerXpLevel = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x90; }
};

} // namespace network::packet::s2c::play
