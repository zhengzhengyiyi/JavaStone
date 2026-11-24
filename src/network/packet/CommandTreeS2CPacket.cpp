#include "network/packet/CommandTreeS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CommandTreeS2CPacket::read(PacketByteBuf& buf) {
    const int count = buf.readVarInt();
    nodes.clear();
    nodes.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        Node node;
        node.isArgument = buf.readBoolean();
        node.name = buf.readString(32767);
        const int children = buf.readVarInt();
        node.children.reserve(static_cast<std::size_t>(children));
        for (int c = 0; c < children; ++c) node.children.push_back(buf.readVarInt());
        nodes.push_back(std::move(node));
    }
    rootIndex = buf.readVarInt();
}

void CommandTreeS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<std::int32_t>(nodes.size()));
    for (const auto& node : nodes) {
        buf.writeBoolean(node.isArgument);
        buf.writeString(node.name, 32767);
        buf.writeVarInt(static_cast<std::int32_t>(node.children.size()));
        for (const int child : node.children) buf.writeVarInt(child);
    }
    buf.writeVarInt(rootIndex);
}

} // namespace network::packet::s2c::play
