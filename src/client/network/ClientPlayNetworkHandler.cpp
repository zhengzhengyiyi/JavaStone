#include "client/network/ClientPlayNetworkHandler.h"
#include "network/PacketByteBuf.h"
#include "network/packet/TeleportConfirmC2SPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "inventory/PlayerInventory.h"
#include "util/Logger.h"

namespace client::network {

ClientPlayNetworkHandler::ClientPlayNetworkHandler(SendPacketCallback sendPacket)
    : sendPacket_(std::move(sendPacket)) {
}

void ClientPlayNetworkHandler::sendChatMessage(const std::string& message) {
    ::network::packet::c2s::play::ChatMessageC2SPacket packet;
    packet.chatMessage = message;
    sendPacket_(packet);
}

void ClientPlayNetworkHandler::sendPacket(std::shared_ptr<::network::Packet> packet) {
    sendPacket_(*packet);
}

void ClientPlayNetworkHandler::handlePacket(const ::network::Packet& packet) {
    if (auto chatPacket = dynamic_cast<const ::network::packet::s2c::play::ChatMessageS2CPacket*>(&packet)) {
        onChatMessage(*chatPacket);
    } else if (auto gameJoinPacket = dynamic_cast<const ::network::packet::s2c::play::GameJoinS2CPacket*>(&packet)) {
        onGameJoin(*gameJoinPacket);
    } else if (auto chunkPacket = dynamic_cast<const ::network::packet::s2c::play::ChunkDataS2CPacket*>(&packet)) {
        onChunkData(*chunkPacket);
    } else if (auto positionPacket = dynamic_cast<const ::network::packet::s2c::play::PlayerPositionLookS2CPacket*>(&packet)) {
        onPlayerPositionLook(*positionPacket);
    } else if (auto blockUpdate = dynamic_cast<const ::network::packet::s2c::play::BlockUpdateS2CPacket*>(&packet)) {
        onBlockUpdate(*blockUpdate);
    } else if (auto gameState = dynamic_cast<const ::network::packet::s2c::play::GameStateChangeS2CPacket*>(&packet)) {
        onGameStateChange(*gameState);
    } else if (auto entityDamage = dynamic_cast<const ::network::packet::s2c::play::EntityDamageS2CPacket*>(&packet)) {
        onEntityDamage(*entityDamage);
    } else if (auto entityPosition = dynamic_cast<const ::network::packet::s2c::play::EntityPositionS2CPacket*>(&packet)) {
        onEntityPosition(*entityPosition);
    } else if (auto entitySpawn = dynamic_cast<const ::network::packet::s2c::play::EntitySpawnS2CPacket*>(&packet)) {
        onEntitySpawn(*entitySpawn);
    } else if (auto entityDespawn = dynamic_cast<const ::network::packet::s2c::play::EntityDespawnS2CPacket*>(&packet)) {
        onEntityDespawn(*entityDespawn);
    } else if (auto slotUpdate = dynamic_cast<const ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket*>(&packet)) {
        if (slotUpdate->slot >= 0 && slotUpdate->slot < inventory::PlayerInventory::SLOT_COUNT &&
            slotUpdate->stack.count >= 0 && slotUpdate->stack.count <= 64 &&
            inventorySlotUpdateCallback_) {
            inventorySlotUpdateCallback_(slotUpdate->slot, slotUpdate->stack);
        }
    } else if (auto healthUpdate = dynamic_cast<const ::network::packet::s2c::play::HealthUpdateS2CPacket*>(&packet)) {
        onHealthUpdate(*healthUpdate);
    } else if (auto itemSpawn = dynamic_cast<const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket*>(&packet)) {
        onDroppedItemSpawn(*itemSpawn);
    } else if (auto dimensionChange = dynamic_cast<const ::network::packet::s2c::play::DimensionChangeS2CPacket*>(&packet)) {
        if (dimensionChangeCallback_) dimensionChangeCallback_(*dimensionChange);
    } else if (auto bossBar = dynamic_cast<const ::network::packet::s2c::play::BossBarS2CPacket*>(&packet)) {
        onBossBar(*bossBar);
    } else if (auto keepAlive = dynamic_cast<const ::network::packet::s2c::play::KeepAliveS2CPacket*>(&packet)) {
        // Keep-alives are handled at the connection level; ignore here.
        (void)keepAlive;
    }
}

void ClientPlayNetworkHandler::handlePacket(std::unique_ptr<::network::Packet> packet) {
    if (packet) handlePacket(*packet);
}

void ClientPlayNetworkHandler::onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) {
    if (gameJoinCallback_) gameJoinCallback_(packet);
}

void ClientPlayNetworkHandler::onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) {
    // Forward chunk data to UI callback
    if (chunkDataCallback_) {
        chunkDataCallback_(packet.chunkX, packet.chunkZ, packet.blocks, packet.biomes,
                           static_cast<int>(packet.dimension));
    }
}

void ClientPlayNetworkHandler::onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) {
    ::util::Logger::info("Chat", packet.message);
    if (chatMessageCallback_) {
        chatMessageCallback_(packet.message);
    }
}

void ClientPlayNetworkHandler::onPlayerPositionLook(
    const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) {
    if (playerPositionCallback_) {
        playerPositionCallback_(packet.x, packet.y, packet.z, packet.yaw, packet.pitch);
    }
    if (vanillaJavaProtocol_) {
        auto confirm = std::make_shared<::network::packet::c2s::play::TeleportConfirmC2SPacket>();
        confirm->teleportId = packet.teleportId;
        sendPacket_( *confirm );
    }
}

void ClientPlayNetworkHandler::onBlockUpdate(
    const ::network::packet::s2c::play::BlockUpdateS2CPacket& packet) {
    if (blockUpdateCallback_) blockUpdateCallback_(packet);
}

void ClientPlayNetworkHandler::onGameStateChange(
    const ::network::packet::s2c::play::GameStateChangeS2CPacket& packet) {
    if (packet.reason == 3 && gameModeCallback_) {
        gameModeCallback_(static_cast<int>(packet.value));
    }
}

void ClientPlayNetworkHandler::onEntityDamage(
    const ::network::packet::s2c::play::EntityDamageS2CPacket& packet) {
    if (entityDamageCallback_) entityDamageCallback_(packet);
}

void ClientPlayNetworkHandler::onEntityPosition(
    const ::network::packet::s2c::play::EntityPositionS2CPacket& packet) {
    if (entityPositionCallback_) entityPositionCallback_(packet);
}

void ClientPlayNetworkHandler::onEntitySpawn(
    const ::network::packet::s2c::play::EntitySpawnS2CPacket& packet) {
    if (entitySpawnCallback_) entitySpawnCallback_(packet);
}

void ClientPlayNetworkHandler::onEntityDespawn(
    const ::network::packet::s2c::play::EntityDespawnS2CPacket& packet) {
    if (entityDespawnCallback_) entityDespawnCallback_(packet);
}

void ClientPlayNetworkHandler::onHealthUpdate(
    const ::network::packet::s2c::play::HealthUpdateS2CPacket& packet) {
    if (healthUpdateCallback_) {
        healthUpdateCallback_(packet.health, packet.food, packet.saturation, packet.air);
    }
}

void ClientPlayNetworkHandler::onDroppedItemSpawn(
    const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket& packet) {
    if (droppedItemSpawnCallback_) droppedItemSpawnCallback_(packet);
}

void ClientPlayNetworkHandler::setDroppedItemSpawnCallback(
    std::function<void(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket&)> callback) {
    droppedItemSpawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::onBossBar(
    const ::network::packet::s2c::play::BossBarS2CPacket& packet) {
    if (bossBarCallback_) bossBarCallback_(packet);
}

void ClientPlayNetworkHandler::setBossBarCallback(
    std::function<void(const ::network::packet::s2c::play::BossBarS2CPacket&)> callback) {
    bossBarCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setChatMessageCallback(std::function<void(const std::string&)> callback) {
    chatMessageCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int)> callback) {
    chunkDataCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setPlayerPositionCallback(
    std::function<void(double, double, double, float, float)> callback) {
    playerPositionCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setGameJoinCallback(
    std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback) {
    gameJoinCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setBlockUpdateCallback(
    std::function<void(const ::network::packet::s2c::play::BlockUpdateS2CPacket&)> callback) {
    blockUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setGameModeCallback(std::function<void(int)> callback) {
    gameModeCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityDamageCallback(
    std::function<void(const ::network::packet::s2c::play::EntityDamageS2CPacket&)> callback) {
    entityDamageCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityPositionCallback(
    std::function<void(const ::network::packet::s2c::play::EntityPositionS2CPacket&)> callback) {
    entityPositionCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntitySpawnCallback(
    std::function<void(const ::network::packet::s2c::play::EntitySpawnS2CPacket&)> callback) {
    entitySpawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityDespawnCallback(
    std::function<void(const ::network::packet::s2c::play::EntityDespawnS2CPacket&)> callback) {
    entityDespawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setInventorySlotUpdateCallback(
    std::function<void(int, const inventory::ItemStack&)> callback) {
    inventorySlotUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setHealthUpdateCallback(
    std::function<void(float, int, float, int)> callback) {
    healthUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setDimensionChangeCallback(
    std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> callback) {
    dimensionChangeCallback_ = std::move(callback);
}

} // namespace client::network
