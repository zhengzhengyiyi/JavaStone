#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

// Java TitleS2CPacket (play): shows a title/subtitle/actionbar overlay,
// adjusts the title timings, or clears/resets the display. `title` is a
// §-formatted string (already flattened from the text component).
// Actions mirror Java TitleS2CPacket.Action ordinals:
//   0=TITLE 1=SUBTITLE 2=ACTIONBAR 3=TIMES 4=CLEAR 5=RESET
class TitleS2CPacket final : public Packet {
public:
    enum Action : std::int32_t {
        TITLE = 0,
        SUBTITLE = 1,
        ACTIONBAR = 2,
        TIMES = 3,
        CLEAR = 4,
        RESET = 5,
    };

    std::int32_t action = TITLE;
    std::string title;
    std::int32_t fadeInTicks = -1;
    std::int32_t stayTicks = -1;
    std::int32_t fadeOutTicks = -1;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x95; }
};

} // namespace network::packet::s2c::play
