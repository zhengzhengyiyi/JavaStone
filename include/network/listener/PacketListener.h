#pragma once

namespace network::listener {

/**
 * Base packet listener interface
 * Mirrors net.minecraft.network.listener.PacketListener
 */
class PacketListener {
public:
    virtual ~PacketListener() = default;
};

} // namespace network::listener
