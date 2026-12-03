#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

// Private-protocol trade request: execute offer `offerIndex` of the
// merchant `entityId`'s current offer list (auto-pays from inventory).
class MerchantTradeC2SPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    std::int32_t offerIndex = -1;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x85; }
};

} // namespace network::packet::c2s::play
