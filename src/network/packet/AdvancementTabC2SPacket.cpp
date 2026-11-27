#include "network/packet/AdvancementTabC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void AdvancementTabC2SPacket::read(PacketByteBuf& buf) {
    action = static_cast<Action>(buf.readVarInt());
    if (action == Action::OPENED_TAB) {
        tabId = buf.readString(32767);
    }
}

void AdvancementTabC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<int>(action));
    if (action == Action::OPENED_TAB) {
        buf.writeString(tabId, 32767);
    }
}

void ResourcePackStatusC2SPacket::read(PacketByteBuf& buf) {
    status = static_cast<Status>(buf.readVarInt());
}

void ResourcePackStatusC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<int>(status));
}

void CustomPayloadC2SPacket::read(PacketByteBuf& buf) {
    channel = buf.readString(32767);
    const int size = buf.readableBytes();
    data.resize(static_cast<std::size_t>(size));
    buf.readBytes(data.data(), size);
}

void CustomPayloadC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeString(channel, 32767);
    buf.writeBytes(data.data(), data.size());
}

} // namespace network::packet::c2s::play
