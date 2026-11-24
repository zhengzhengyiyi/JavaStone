#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Click Window (client to server).
 * Carries a Java-style container click; the Java translator encodes it as
 * Java ClickWindowC2SPacket (0x09). `stack` is the expected stack of the
 * clicked slot after the click, which the server validates.
 */
class ClickWindowC2SPacket final : public Packet {
public:
    enum class ActionType : std::int32_t {
        PICKUP = 0,
        QUICK_MOVE = 1,
        SWAP = 2,
        CLONE = 3,
        THROW = 4,
        QUICK_CRAFT = 5,
        PICKUP_ALL = 6,
    };

    int syncId = 0;
    int slot = -999;
    int button = 0;
    std::int16_t transactionId = 0;
    ActionType actionType = ActionType::PICKUP;
    inventory::ItemStack stack;

    int getId() const override { return 0x8A; }
    void read(PacketByteBuf&) override {}
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
