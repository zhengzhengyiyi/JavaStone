#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::c2s::status {

class QueryRequestC2SPacket final : public Packet {
public:
    void read(PacketByteBuf&) override {}
    void write(PacketByteBuf&) const override {}
    int getId() const override { return 0x00; }
};

class QueryPingC2SPacket final : public Packet {
public:
    std::int64_t payload = 0;
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x01; }
};

} // namespace network::packet::c2s::status

namespace network::packet::s2c::status {

class QueryResponseS2CPacket final : public Packet {
public:
    std::string json;
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x00; }
};

class QueryPongS2CPacket final : public Packet {
public:
    std::int64_t payload = 0;
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x01; }
};

} // namespace network::packet::s2c::status
