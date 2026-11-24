#pragma once

#include "network/NetworkState.h"
#include "network/PacketByteBuf.h"
#include "network/JavaClientTranslator.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <vector>

namespace network {

class Packet;

/**
 * Network connection handler
 * Handles packet encoding/decoding and state management.
 *
 * This is the codec used by the real socket transport (ClientConnection /
 * ServerConnection). It frames packets with a VarInt length prefix and a
 * VarInt packet id, exactly like Minecraft's wire format. Incoming bytes are
 * accumulated in a receive buffer so partial TCP reads and packets split
 * across multiple recv() calls are handled correctly.
 */
class NetworkConnection {
public:
    using PacketHandler = std::function<void(std::unique_ptr<Packet>)>;

    NetworkConnection();
    ~NetworkConnection() = default;

    /**
     * Set the current network state. Decoding looks up packet ids by state.
     */
    void setState(NetworkState state);

    /**
     * Get the current network state
     */
    NetworkState getState() const { return state_; }

    /**
     * Set which side this connection decodes. CLIENTBOUND = packets the
     * client receives (server -> client); SERVERBOUND = packets the server
     * receives (client -> server).
     */
    void setSide(NetworkSide side);
    void setVanillaJavaProtocol(bool enabled) { vanillaJavaProtocol_ = enabled; }
    bool usesVanillaJavaProtocol() const { return vanillaJavaProtocol_; }

    /**
     * Set packet handler for received packets
     */
    void setPacketHandler(PacketHandler handler);

    /**
     * Encode a packet into a length-prefixed frame ready to send over a
     * socket. Returns [length varint][packet id varint][payload bytes].
     */
    std::vector<std::uint8_t> encodePacket(const Packet& packet);

    /**
     * Feed received raw bytes into the receive buffer and extract as many
     * complete framed packets as are available, dispatching each to the
     * packet handler. Safe to call with arbitrary-sized chunks from recv().
     */
    void feed(const std::uint8_t* data, std::size_t length);

    /**
     * Convenience overload kept for compatibility with existing callers.
     */
    void processData(const std::vector<std::uint8_t>& data);

    /**
     * Early-packet buffer for the login -> play handoff. Packets that arrive
     * after GameJoin but before the in-game screen installs its handler would
     * otherwise be dropped (e.g. the initial ChunkData stream). The interim
     * handler stashes them here; the new handler drains and replays them.
     */
    void bufferEarlyPacket(std::unique_ptr<Packet> packet);
    std::deque<std::unique_ptr<Packet>> drainEarlyPackets();
    std::size_t earlyPacketCount() const { return earlyPackets_.size(); }

private:
    NetworkState state_ = NetworkState::HANDSHAKING;
    NetworkSide side_ = NetworkSide::CLIENTBOUND;
    bool vanillaJavaProtocol_ = false;
    JavaClientTranslator javaTranslator_;
    PacketHandler packetHandler_;
    std::vector<std::uint8_t> receiveBuffer_;
    std::deque<std::unique_ptr<Packet>> earlyPackets_;
};

} // namespace network
