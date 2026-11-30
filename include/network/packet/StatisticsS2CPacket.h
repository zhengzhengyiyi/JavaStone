#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Statistics packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.StatisticsS2CPacket sent in
 * reply to ClientStatusC2SPacket REQUEST_STATS. The translator resolves the
 * Java registry ids to namespaced identifiers, so entries arrive already in
 * the stat::StatHandler "type:value" form.
 */
class StatisticsS2CPacket final : public Packet {
public:
    struct Entry {
        std::string type;   // mined/crafted/used/broken/picked_up/dropped/killed/killed_by/custom
        std::string value;  // namespaced block/item/entity/custom-stat id
        int count = 0;
    };

    std::vector<Entry> entries;

    void read(PacketByteBuf&) override {}
    void write(PacketByteBuf&) const override {}
    int getId() const override { return 0x07; }
};

} // namespace network::packet::s2c::play
