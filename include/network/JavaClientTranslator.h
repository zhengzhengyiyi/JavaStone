#pragma once

#include "network/NetworkState.h"
#include "network/PacketByteBuf.h"

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace network {

class Packet;

/**
 * Java Edition 1.16.1 (protocol 736) client translator.
 *
 * This is only used for remote TCP clients (ClientConnection sets
 * vanillaJavaProtocol_). It owns login compression state and translates
 * Java clientbound PLAY frames into the internal packet objects consumed by
 * ClientPlayNetworkHandler. Local/in-memory and DedicatedServer traffic do
 * not use this class.
 */
class JavaClientTranslator {
public:
    JavaClientTranslator() = default;

    /**
     * Decode one clientbound frame body (the bytes after the VarInt frame
     * length). Handles Login Set Compression and zlib packet compression,
     * then translates the Java packet payload into an internal Packet.
     * Returns nullptr for packets that are consumed internally or unknown.
     */
    std::unique_ptr<Packet> decodeClientboundFrame(const std::vector<std::uint8_t>& frame,
                                                   NetworkState state);

    /**
     * Encode an outgoing serverbound packet using the Java wire format,
     * including compression once the server enables it.
     */
    std::vector<std::uint8_t> encodeServerboundPacket(const Packet& packet);

private:
    struct RemoteEntityState {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        float yaw = 0.0f;
        float pitch = 0.0f;
        bool onGround = false;
        int dimension = 0;
        bool isItem = false;
        bool isPlayer = false;
        bool isItemFrame = false;
        bool itemStackPending = false;
        int itemId = 0;
        int count = 0;
    };

    std::unique_ptr<Packet> decodeLoginPacket(std::int32_t packetId, PacketByteBuf& buf);
    std::unique_ptr<Packet> decodePlayPacket(std::int32_t packetId, PacketByteBuf& buf);
    std::unique_ptr<Packet> decodeEntityTrackerUpdate(PacketByteBuf& buf);
    std::unique_ptr<Packet> decodeEntityMovePacket(std::int32_t packetId, PacketByteBuf& buf);
    void setDimensionFromJavaIdentifier(const std::string& identifier);

    int compressionThreshold_ = -1;
    int currentDimension_ = 0; // world::Dimension ordinal
    // Last decoded full chunk per chunk coordinate, used to keep partial
    // (isFullChunk=false) ChunkData packets from erasing untouched sections.
    // Cleared whenever the dimension changes.
    std::unordered_map<std::uint64_t, std::vector<std::uint16_t>> chunkBlocks_;
    // Last known Java entity state, needed to turn relative EntityS2CPacket
    // movement into the internal absolute EntityPositionS2CPacket format.
    std::unordered_map<int, RemoteEntityState> entityStates_;
};

} // namespace network
