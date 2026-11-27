#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Java VehicleMoveC2SPacket (serverbound 0x15): vehicle position while riding.
class VehicleMoveC2SPacket final : public Packet {
public:
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;

    int getId() const override { return 0x15; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java BoatPaddleStateC2SPacket (serverbound 0x16).
class BoatPaddleStateC2SPacket final : public Packet {
public:
    bool leftPaddling = false;
    bool rightPaddling = false;

    int getId() const override { return 0x16; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
