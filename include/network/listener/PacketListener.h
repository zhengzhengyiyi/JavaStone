#pragma once

#include <string>

namespace network::listener {

/**
 * Base packet listener interface
 * Mirrors net.minecraft.network.listener.PacketListener.
 * Java also exposes getConnection() (the ClientConnection transport);
 * our handlers own their transport callbacks directly, so only the
 * disconnect notification is part of the contract.
 */
class PacketListener {
public:
    virtual ~PacketListener() = default;

    // Java PacketListener.onDisconnected(Text reason).
    virtual void onDisconnected(const std::string& reason) = 0;
};

} // namespace network::listener
