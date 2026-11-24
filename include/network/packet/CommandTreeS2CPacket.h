#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Server command tree (Declare Commands) produced by the Java translator.
 * Stores a flattened Brigadier tree: literals keep their text, argument
 * nodes keep their argument name. Only the structure needed for local
 * literal suggestions is retained.
 */
class CommandTreeS2CPacket : public Packet {
public:
    struct Node {
        bool isArgument = false;
        std::string name;
        std::vector<int> children;
    };

    std::vector<Node> nodes;
    int rootIndex = 0;

    int getId() const override { return 0x86; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
