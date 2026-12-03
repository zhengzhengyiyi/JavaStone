#pragma once

#include "network/Packet.h"
#include "village/VillagerData.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

// Private-protocol merchant open/update: sent when the player right-clicks
// a villager and after every trade/level-up while the screen is open.
class OpenMerchantS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    std::string title;              // e.g. "Farmer" (empty = "Villager")
    int level = 1;
    int experience = 0;             // villager xp toward next level
    std::vector<village::TradeOffer> offers;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x8D; }
};

} // namespace network::packet::s2c::play
