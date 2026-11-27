#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Java QueryBlockNbtC2SPacket (serverbound 0x01): ctrl+pick block NBT query.
class QueryBlockNbtC2SPacket final : public Packet {
public:
    int transactionId = 0;
    long blockPosLong = 0;

    int getId() const override { return 0x01; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java QueryEntityNbtC2SPacket (serverbound 0x0D): ctrl+pick entity NBT query.
class QueryEntityNbtC2SPacket final : public Packet {
public:
    int transactionId = 0;
    int entityId = 0;

    int getId() const override { return 0x0D; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java ButtonClickC2SPacket (serverbound 0x08): container button (recipe
// book toggle, enchantment, etc.).
class ButtonClickC2SPacket final : public Packet {
public:
    int syncId = 0;
    int buttonId = 0;

    int getId() const override { return 0x08; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java SpectatorTeleportC2SPacket (serverbound 0x2B): spectator entity teleport.
class SpectatorTeleportC2SPacket final : public Packet {
public:
    std::uint8_t uuid[16]{};

    int getId() const override { return 0x2B; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
