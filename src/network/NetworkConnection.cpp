#include "network/NetworkConnection.h"
#include "network/NetworkState.h"
#include "network/PacketByteBuf.h"

namespace network {

NetworkConnection::NetworkConnection() : side_(NetworkSide::CLIENTBOUND) {
}

void NetworkConnection::setState(NetworkState state) {
    state_ = state;
}

void NetworkConnection::setPacketHandler(PacketHandler handler) {
    packetHandler_ = std::move(handler);
}

void NetworkConnection::sendPacket(const Packet& packet) {
    // Serialize packet to buffer
    PacketByteBuf buf;
    packet.write(buf);

    // Prepend packet ID and length
    PacketByteBuf fullPacket;
    int packetId = packet.getId();
    fullPacket.writeVarInt(packetId);
    fullPacket.writeBytes(buf.getData().data(), buf.getData().size());

    // Prepend length (varint)
    PacketByteBuf lengthPrefixed;
    lengthPrefixed.writeVarInt(static_cast<std::int32_t>(fullPacket.getData().size()));
    lengthPrefixed.writeBytes(fullPacket.getData().data(), fullPacket.getData().size());

    // TODO: Send lengthPrefixed.getData() over actual network
    // For now, this is a placeholder
}

void NetworkConnection::processData(const std::vector<std::uint8_t>& data) {
    PacketByteBuf buf(data);

    // Read packet length (varint)
    std::int32_t length = buf.readVarInt();

    // Read packet ID
    std::int32_t packetId = buf.readVarInt();

    // Create packet from ID
    auto& registry = NetworkStateRegistry::getInstance();
    auto packet = registry.createPacket(state_, side_, packetId);

    if (packet) {
        // Read packet data
        packet->read(buf);

        // Call handler
        if (packetHandler_) {
            packetHandler_(std::move(packet));
        }
    }
}

} // namespace network
