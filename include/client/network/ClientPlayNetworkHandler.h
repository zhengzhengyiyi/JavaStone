#pragma once

#include "network/listener/ClientPlayPacketListener.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/GameStateChangeS2CPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "inventory/ItemStack.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/NetworkConnection.h"
#include "network/Packet.h"

#include <functional>
#include <memory>

namespace client::network {

/**
 * Client-side play network handler
 * Mirrors net.minecraft.client.network.ClientPlayNetworkHandler
 * - Sends packets to server
 * - Receives packets from server
 */
class ClientPlayNetworkHandler : public ::network::listener::ClientPlayPacketListener {
public:
    using SendPacketCallback = std::function<void(const ::network::Packet&)>;

    explicit ClientPlayNetworkHandler(SendPacketCallback sendPacket);

    // Outgoing: send chat/command to server
    void sendChatMessage(const std::string& message);

    // Outgoing: send any packet to server
    void sendPacket(std::shared_ptr<::network::Packet> packet);

    // Incoming: dispatch a decoded server->client packet to the right
    // listener method. Used by both the in-memory bridge and the real socket
    // transport so there is a single receive path.
    void handlePacket(const ::network::Packet& packet);
    void handlePacket(std::unique_ptr<::network::Packet> packet);
    void setVanillaJavaProtocol(bool enabled) { vanillaJavaProtocol_ = enabled; }

    void onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) override;
    void onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) override;
    void onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) override;
    void onPlayerPositionLook(const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) override;
    void onBlockUpdate(const ::network::packet::s2c::play::BlockUpdateS2CPacket& packet) override;
    void onGameStateChange(const ::network::packet::s2c::play::GameStateChangeS2CPacket& packet);
    void onEntityDamage(const ::network::packet::s2c::play::EntityDamageS2CPacket& packet);
    void onEntityPosition(const ::network::packet::s2c::play::EntityPositionS2CPacket& packet);
    void onEntitySpawn(const ::network::packet::s2c::play::EntitySpawnS2CPacket& packet);
    void onEntityDespawn(const ::network::packet::s2c::play::EntityDespawnS2CPacket& packet);
    void onHealthUpdate(const ::network::packet::s2c::play::HealthUpdateS2CPacket& packet);
    void onDroppedItemSpawn(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket& packet);
    void onBossBar(const ::network::packet::s2c::play::BossBarS2CPacket& packet);

    // Callback for UI to receive chat messages
    void setChatMessageCallback(std::function<void(const std::string&)> callback);

    // Callback for UI to receive chunk data (dimension is the world::Dimension
    // ordinal carried by ChunkDataS2CPacket so stale chunks can be dropped).
    void setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int dimension)> callback);
    void setPlayerPositionCallback(std::function<void(double, double, double, float, float)> callback);

    // Last known game-join state (seed, spawn, view distance) received from
    // the server. The multiplayer client reads this when entering the world.
    void setGameJoinCallback(std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback);
    void setBlockUpdateCallback(std::function<void(const ::network::packet::s2c::play::BlockUpdateS2CPacket&)> callback);
    void setGameModeCallback(std::function<void(int)> callback);
    void setEntityDamageCallback(std::function<void(const ::network::packet::s2c::play::EntityDamageS2CPacket&)> callback);
    void setEntityPositionCallback(std::function<void(const ::network::packet::s2c::play::EntityPositionS2CPacket&)> callback);
    void setEntitySpawnCallback(std::function<void(const ::network::packet::s2c::play::EntitySpawnS2CPacket&)> callback);
    void setEntityDespawnCallback(std::function<void(const ::network::packet::s2c::play::EntityDespawnS2CPacket&)> callback);
    void setInventorySlotUpdateCallback(std::function<void(int, const inventory::ItemStack&)> callback);
    void setHealthUpdateCallback(std::function<void(float, int, float, int)> callback);
    void setDroppedItemSpawnCallback(std::function<void(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket&)> callback);
    void setBossBarCallback(std::function<void(const ::network::packet::s2c::play::BossBarS2CPacket&)> callback);
    // Fired when the server switches the player's dimension (portal travel);
    // the client must swap its world snapshot before later packets arrive.
    void setDimensionChangeCallback(std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> callback);

private:
    SendPacketCallback sendPacket_;
    std::function<void(const std::string&)> chatMessageCallback_;
    std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int)> chunkDataCallback_;
    std::function<void(double, double, double, float, float)> playerPositionCallback_;
    std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> gameJoinCallback_;
    std::function<void(const ::network::packet::s2c::play::BlockUpdateS2CPacket&)> blockUpdateCallback_;
    std::function<void(int)> gameModeCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityDamageS2CPacket&)> entityDamageCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityPositionS2CPacket&)> entityPositionCallback_;
    std::function<void(const ::network::packet::s2c::play::EntitySpawnS2CPacket&)> entitySpawnCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityDespawnS2CPacket&)> entityDespawnCallback_;
    std::function<void(int, const inventory::ItemStack&)> inventorySlotUpdateCallback_;
    std::function<void(float, int, float, int)> healthUpdateCallback_;
    std::function<void(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket&)> droppedItemSpawnCallback_;
    std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> dimensionChangeCallback_;
    std::function<void(const ::network::packet::s2c::play::BossBarS2CPacket&)> bossBarCallback_;
    bool vanillaJavaProtocol_ = false;
};

} // namespace client::network
