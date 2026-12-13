#include "network/NetworkConnection.h"
#include "network/NetworkState.h"
#include "network/Packet.h"
#include "network/PacketByteBuf.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "util/Logger.h"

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
    if (vanillaJavaProtocol_) {
        return javaTranslator_.encodeServerboundPacket(packet);
    }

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

        // Extract the frame body (id varint + payload, or the Java compression
        // prefix + payload once Set Compression has been received).
        const std::size_t bodyStart = consumed + lengthBytes;
        std::vector<std::uint8_t> body(receiveBuffer_.begin() + bodyStart,
                                       receiveBuffer_.begin() + bodyStart + frameLength);
        consumed = bodyStart + frameLength;

        if (vanillaJavaProtocol_ &&
            side_ == NetworkSide::CLIENTBOUND) {
            util::Logger::debug("Net", "Java clientbound frame state=" +
                std::to_string(static_cast<int>(state_)) + " size=" +
                std::to_string(body.size()));
            std::unique_ptr<Packet> packet;
            try {
                packet = javaTranslator_.decodeClientboundFrame(body, state_);
            } catch (const std::exception& e) {
                util::Logger::debug("Net", "Java packet decode failed: " +
                    std::string(e.what()) + " frameSize=" + std::to_string(body.size()));
                packet.reset();
            } catch (...) {
                util::Logger::debug("Net", "Java packet decode failed (unknown exception), frameSize=" +
                    std::to_string(body.size()));
                packet.reset();
            }
            if (packet && packetHandler_) {
                packetHandler_(std::move(packet));
            }
            continue;
        }

        PacketByteBuf buf(body);
        const std::int32_t packetId = buf.readVarInt();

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
        util::Logger::debug("Net", "Unknown packet id=" + std::to_string(packetId) +
            " state=" + std::to_string(static_cast<int>(state_)) +
            " side=" + std::to_string(static_cast<int>(side_)) +
            " size=" + std::to_string(buf.readableBytes()));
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

void NetworkConnection::bufferEarlyPacket(std::unique_ptr<Packet> packet) {
    // Cap the buffer so a stalled handoff cannot grow memory without bound;
    // oldest packets are dropped first (chat/system packets matter less than
    // the chunk stream, but ordering is preserved for what remains).
    constexpr std::size_t kMaxEarlyPackets = 8192;
    if (earlyPackets_.size() >= kMaxEarlyPackets) earlyPackets_.pop_front();
    earlyPackets_.push_back(std::move(packet));
}

std::deque<std::unique_ptr<Packet>> NetworkConnection::drainEarlyPackets() {
    std::deque<std::unique_ptr<Packet>> out;
    out.swap(earlyPackets_);
    return out;
}

} // namespace network
