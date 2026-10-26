#pragma once

#include "network/Packet.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace network {

/**
 * Represents the different network states for connection.
 * Mirrors net.minecraft.network.NetworkState
 */
enum class NetworkState {
    HANDSHAKING = -1,
    PLAY = 0,
    STATUS = 1,
    LOGIN = 2
};

/**
 * Represents which side of the connection (client or server).
 * Mirrors net.minecraft.network.NetworkSide
 */
enum class NetworkSide {
    CLIENTBOUND,
    SERVERBOUND
};

/**
 * Packet factory function type
 */
using PacketFactory = std::function<std::unique_ptr<Packet>()>;

/**
 * NetworkState with packet registry
 * Mirrors net.minecraft.network.NetworkState with packet ID mapping
 */
class NetworkStateRegistry {
public:
    static NetworkStateRegistry& getInstance();

    /**
     * Register a packet for a specific state and side
     */
    void registerPacket(NetworkState state, NetworkSide side, int id, PacketFactory factory);

    /**
     * Get packet ID for a packet class
     */
    std::optional<int> getPacketId(NetworkState state, NetworkSide side, const Packet& packet) const;

    /**
     * Create packet from ID
     */
    std::unique_ptr<Packet> createPacket(NetworkState state, NetworkSide side, int id) const;

    /**
     * Get state by ID
     */
    static std::optional<NetworkState> byId(int id);

private:
    NetworkStateRegistry() = default;

    using PacketMap = std::map<int, PacketFactory>;
    using SideMap = std::map<NetworkSide, PacketMap>;
    using StateMap = std::map<NetworkState, SideMap>;

    StateMap packetRegistry_;
};

} // namespace network
