#pragma once

#include "network/NetworkState.h"
#include "network/PacketByteBuf.h"

#include <functional>
#include <memory>
#include <vector>

namespace network {

class Packet;

/**
 * Network connection handler
 * Handles packet encoding/decoding and state management
 */
class NetworkConnection {
public:
    using PacketHandler = std::function<void(std::unique_ptr<Packet>)>;

    NetworkConnection();
    ~NetworkConnection() = default;

    /**
     * Set the current network state
     */
    void setState(NetworkState state);

    /**
     * Get the current network state
     */
    NetworkState getState() const { return state_; }

    /**
     * Set packet handler for received packets
     */
    void setPacketHandler(PacketHandler handler);

    /**
     * Send a packet through the connection
     */
    void sendPacket(const Packet& packet);

    /**
     * Process received raw data
     */
    void processData(const std::vector<std::uint8_t>& data);

private:
    NetworkState state_ = NetworkState::HANDSHAKING;
    NetworkSide side_;
    PacketHandler packetHandler_;
};

} // namespace network
