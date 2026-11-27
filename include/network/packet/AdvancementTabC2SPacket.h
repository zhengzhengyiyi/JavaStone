#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::c2s::play {

// Java AdvancementTabC2SPacket (serverbound 0x20): advancement screen tab.
class AdvancementTabC2SPacket final : public Packet {
public:
    enum class Action { OPENED_TAB = 0, CLOSED_SCREEN = 1 };

    Action action = Action::CLOSED_SCREEN;
    // Only present for OPENED_TAB; "namespace:path" identifier string.
    std::string tabId;

    int getId() const override { return 0x20; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java ResourcePackStatusC2SPacket (serverbound 0x1F).
class ResourcePackStatusC2SPacket final : public Packet {
public:
    enum class Status {
        SUCCESSFULLY_LOADED = 0,
        DECLINED = 1,
        FAILED_DOWNLOAD = 2,
        ACCEPTED = 3,
    };

    Status status = Status::DECLINED;

    int getId() const override { return 0x1F; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java CustomPayloadC2SPacket (serverbound 0x0B): plugin/brand channel data.
class CustomPayloadC2SPacket final : public Packet {
public:
    std::string channel;
    std::vector<std::uint8_t> data;

    int getId() const override { return 0x0B; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
