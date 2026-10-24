#pragma once

namespace network {

/**
 * Represents the different network states for connection.
 * Mirrors net.minecraft.network.NetworkState
 */
enum class NetworkState {
    HANDSHAKING,
    PLAY,
    STATUS,
    LOGIN
};

/**
 * Represents which side of the connection (client or server).
 * Mirrors net.minecraft.network.NetworkSide
 */
enum class NetworkSide {
    CLIENTBOUND,
    SERVERBOUND
};

}
