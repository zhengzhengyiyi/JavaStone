#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet::c2s::play {

// Java RenameItemC2SPacket (serverbound 0x1E): anvil rename field.
class RenameItemC2SPacket final : public Packet {
public:
    std::string itemName;

    int getId() const override { return 0x1E; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java SelectVillagerTradeC2SPacket (serverbound 0x21).
class SelectVillagerTradeC2SPacket final : public Packet {
public:
    int tradeId = 0;

    int getId() const override { return 0x21; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java UpdateBeaconC2SPacket (serverbound 0x22).
class UpdateBeaconC2SPacket final : public Packet {
public:
    int primaryEffectId = -1;
    int secondaryEffectId = -1;

    int getId() const override { return 0x22; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
