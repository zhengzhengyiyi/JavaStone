#pragma once

#include <memory>
#include <string>

namespace network {

class PacketByteBuf;

/**
 * Base class for all network packets.
 * Mirrors net.minecraft.network.Packet
 */
class Packet {
public:
    virtual ~Packet() = default;

    /**
     * Read packet data from the buffer
     */
    virtual void read(PacketByteBuf& buf) = 0;

    /**
     * Write packet data to the buffer
     */
    virtual void write(PacketByteBuf& buf) const = 0;

    /**
     * Get the packet ID for this packet type
     */
    virtual int getId() const = 0;
};

} // namespace network
