#include "network/NetworkConnection.h"
#include "network/NetworkState.h"
#include "network/Packet.h"
#include "network/PacketByteBuf.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/ChunkDataS2CPacket.h"

#include <algorithm>
#include <cstring>

namespace network {

NetworkConnection::NetworkConnection() = default;

void NetworkConnection::setState(NetworkState state) {
    state_ = state;
}

void NetworkConnection::setSide(NetworkSide side) {
    side_ = side;
}

void NetworkConnection::setPacketHandler(PacketHandler handler) {
    packetHandler_ = std::move(handler);
}

std::vector<std::uint8_t> NetworkConnection::encodePacket(const Packet& packet) {
    // Body = packet id (varint) + payload
    PacketByteBuf body;
    body.writeVarInt(packet.getId());
    packet.write(body);

    // Frame = length of body (varint) + body
    PacketByteBuf frame;
    frame.writeVarInt(static_cast<std::int32_t>(body.getData().size()));
    frame.writeBytes(body.getData().data(), body.getData().size());
    return frame.getData();
}

namespace {

// Attempt to read a VarInt from a byte buffer. Returns the number of bytes
// consumed in bytesReadOut (0 if not enough bytes are available yet). Sets
// *ok = false and returns 0 if the buffer does not contain a full varint.
int readVarIntFromBuffer(const std::vector<std::uint8_t>& buffer,
                         std::size_t offset,
                         std::int32_t& valueOut,
                         bool& ok) {
    ok = false;
    std::int32_t result = 0;
    int shift = 0;
    for (int count = 0; count < 5; ++count) {
        if (offset + count >= buffer.size()) {
            return 0; // need more bytes
        }
        const std::uint8_t byte = buffer[offset + count];
        result |= static_cast<std::int32_t>(byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            ok = true;
            valueOut = result;
            return count + 1;
        }
        shift += 7;
    }
    // More than 5 bytes without termination: malformed, consume one byte to
    // avoid an infinite loop and report failure.
    ok = false;
    return 1;
}

} // namespace

void NetworkConnection::feed(const std::uint8_t* data, std::size_t length) {
    if (length > 0) {
        receiveBuffer_.insert(receiveBuffer_.end(), data, data + length);
    }

    std::size_t consumed = 0;
    while (consumed < receiveBuffer_.size()) {
        // Read the frame length varint.
        bool ok = false;
        std::int32_t frameLength = 0;
        int lengthBytes = readVarIntFromBuffer(receiveBuffer_, consumed, frameLength, ok);
        if (!ok) {
            break; // incomplete varint, wait for more bytes
        }
        if (frameLength <= 0 || frameLength > 32 * 1024 * 1024) {
            // Malformed frame; drop everything to resync.
            receiveBuffer_.clear();
            return;
        }
        if (consumed + lengthBytes + static_cast<std::size_t>(frameLength) > receiveBuffer_.size()) {
            break; // incomplete frame, wait for more bytes
        }

        // Extract the frame body (id varint + payload).
        const std::size_t bodyStart = consumed + lengthBytes;
        std::vector<std::uint8_t> body(receiveBuffer_.begin() + bodyStart,
                                       receiveBuffer_.begin() + bodyStart + frameLength);
        consumed = bodyStart + frameLength;

        PacketByteBuf buf(body);
        const std::int32_t packetId = buf.readVarInt();

        if (vanillaJavaProtocol_ && state_ == NetworkState::PLAY &&
            side_ == NetworkSide::CLIENTBOUND) {
            if (packetId == 0x25) {
                auto join = std::make_unique<packet::s2c::play::GameJoinS2CPacket>();
                try {
                    join->entityId = buf.readInt();
                    const std::uint8_t gameModeAndFlags = buf.readUnsignedByte();
                    join->gameMode = gameModeAndFlags & 0x07;
                    join->dimensionType = std::to_string(buf.readInt());
                    join->maxPlayers = static_cast<std::int8_t>(buf.readUnsignedByte());
                    join->levelType = buf.readString(16);
                    join->viewDistance = buf.readVarInt();
                    join->reducedDebugInfo = buf.readBoolean();
                    join->enableRespawnScreen = true;
                    join->worldSeed = 0;
                    join->spawnX = 0.0;
                    join->spawnY = 80.0;
                    join->spawnZ = 0.0;
                    join->levelName.clear();
                } catch (...) {
                    continue;
                }
                if (packetHandler_) packetHandler_(std::move(join));
                continue;
            }
            if (packetId == 0x21) {
                // Vanilla chunk data contains NBT, palettes, and packed states.
                // Consume the framed packet without applying unsupported chunk contents.
                continue;
            }
        }

        auto& registry = NetworkStateRegistry::getInstance();
        auto packet = registry.createPacket(state_, side_, packetId);
        if (packet) {
            try {
                packet->read(buf);
            } catch (...) {
                // Deserialization error: drop this packet and continue.
                continue;
            }
            if (packetHandler_) {
                packetHandler_(std::move(packet));
            }
        }
        // Unknown packet id: silently drop and continue with the next frame.
    }

    // Remove consumed bytes from the front of the receive buffer.
    if (consumed > 0) {
        receiveBuffer_.erase(receiveBuffer_.begin(),
                             receiveBuffer_.begin() + static_cast<std::ptrdiff_t>(consumed));
    }
}

void NetworkConnection::processData(const std::vector<std::uint8_t>& data) {
    feed(data.data(), data.size());
}

} // namespace network
