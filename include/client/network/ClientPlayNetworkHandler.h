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
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/packet/ItemFrameUpdateS2CPacket.h"
#include "network/packet/RemotePlayerSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/ScoreboardPackets.h"
#include "network/packet/AdvancementPackets.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/SetPassengersS2CPacket.h"
#include "network/packet/PlayerKnockbackS2CPacket.h"
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/CommandSuggestionsS2CPacket.h"
#include "network/packet/CommandTreeS2CPacket.h"
#include "network/packet/HeldItemChangeS2CPacket.h"
#include "network/packet/PlayerListS2CPacket.h"
#include "network/packet/EntityEquipmentS2CPacket.h"
#include "network/packet/MapUpdateS2CPacket.h"
#include "network/packet/EntityVelocityS2CPacket.h"
#include "network/packet/EntitySetHeadYawS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "network/packet/StatisticsS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/s2c/play/ParticleS2CPacket.h"
#include "network/packet/s2c/play/WorldEventS2CPacket.h"
#include "network/packet/UnloadChunkS2CPacket.h"
#include "network/packet/RequestCommandCompletionsC2SPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "inventory/ItemStack.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/NetworkConnection.h"
#include "network/Packet.h"

#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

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

    bool usesVanillaJavaProtocol() const { return vanillaJavaProtocol_; }

    // Outgoing: ask the server for command completions (Java protocol only).
    void requestCommandCompletions(std::int32_t completionId, const std::string& partialCommand);

    // Latest server command-suggestion response, consumed once by the chat UI.
    struct CommandSuggestionsResult {
        std::int32_t completionId = 0;
        std::int32_t start = 0;
        std::int32_t length = 0;
        std::vector<std::string> suggestions;
    };
    std::optional<CommandSuggestionsResult> pollCommandSuggestions();

    // Local literal completions derived from the server's Declare Commands
    // tree (Java protocol only). Returns full replacement input strings.
    std::vector<std::string> commandTreeLiteralSuggestions(const std::string& input);

    // Incoming: dispatch a decoded server->client packet to the right
    // listener method. Used by both the in-memory bridge and the real socket
    // transport so there is a single receive path.
    void handlePacket(const ::network::Packet& packet);
    void handlePacket(std::unique_ptr<::network::Packet> packet);
    void setVanillaJavaProtocol(bool enabled) { vanillaJavaProtocol_ = enabled; }

    // Input gate for the remote join handoff: while enabled, decoded packets
    // are queued instead of dispatched (the InGameScreen registers its UI
    // callbacks during construction — packets arriving in that window, like
    // the initial Inventory sync, would otherwise be dropped). flushInputBuffer
    // disables buffering and replays the queue in order.
    void setInputBuffering(bool enabled) { inputBuffering_ = enabled; }
    void flushInputBuffer();

    void onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) override;
    void onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) override;
    void onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) override;
    void onPlayerPositionLook(const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) override;
    void onBlockUpdate(const ::network::packet::s2c::play::BlockUpdateS2CPacket& packet) override;
    void onGameStateChange(const ::network::packet::s2c::play::GameStateChangeS2CPacket& packet);
    void onEntityDamage(const ::network::packet::s2c::play::EntityDamageS2CPacket& packet);
    // Java CooldownUpdateS2CPacket: item cooldown set/clear (0 = clear).
    void onCooldownUpdate(const ::network::packet::s2c::play::CooldownUpdateS2CPacket& packet);
    void onEntityPosition(const ::network::packet::s2c::play::EntityPositionS2CPacket& packet);
    void onEntitySpawn(const ::network::packet::s2c::play::EntitySpawnS2CPacket& packet);
    void onEntityDespawn(const ::network::packet::s2c::play::EntityDespawnS2CPacket& packet);
    void onHealthUpdate(const ::network::packet::s2c::play::HealthUpdateS2CPacket& packet);
    void onExperienceUpdate(const ::network::packet::s2c::play::ExperienceBarUpdateS2CPacket& packet);
    void onDroppedItemSpawn(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket& packet);
    void onExperienceOrbSpawn(const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket& packet);
    void onItemFrameUpdate(const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket& packet);
    void onBossBar(const ::network::packet::s2c::play::BossBarS2CPacket& packet);

    // Callback for UI to receive chat messages. componentJson carries the
    // original Java text component when available (empty for plain text).
    void setChatMessageCallback(std::function<void(const std::string&, const std::string&)> callback);

    // Callback for UI to receive chunk data (dimension is the world::Dimension
    // ordinal carried by ChunkDataS2CPacket so stale chunks can be dropped).
    // Chunks arriving before this is set (the integrated server starts
    // streaming inside IntegratedGameSession::start, before InGameScreen
    // exists) are buffered and flushed on registration — dropping them
    // left permanent holes the server never resends.
    void setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int dimension)> callback);
    void setPlayerPositionCallback(std::function<void(double, double, double, float, float, int)> callback);

    // Last known game-join state (seed, spawn, view distance) received from
    // the server. The multiplayer client reads this when entering the world.
    void setGameJoinCallback(std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback);
    void setBlockUpdateCallback(std::function<void(const ::network::packet::s2c::play::BlockUpdateS2CPacket&)> callback);
    void setGameModeCallback(std::function<void(int)> callback);
    // Java GameStateChangeS2CPacket GAME_WON (reason 4): value 1.0 shows
    // the end credits on first return to the Overworld, 0.0 does not.
    void setGameWonCallback(std::function<void(float)> callback);
    void setEntityDamageCallback(std::function<void(const ::network::packet::s2c::play::EntityDamageS2CPacket&)> callback);
    void setCooldownUpdateCallback(std::function<void(int itemId, int cooldown)> callback);
    void setEntityPositionCallback(std::function<void(const ::network::packet::s2c::play::EntityPositionS2CPacket&)> callback);
    void setEntityVelocityCallback(std::function<void(const ::network::packet::s2c::play::EntityVelocityS2CPacket&)> callback);
    // Entity head-yaw look direction (Java EntitySetHeadYawS2CPacket); remote
    // player heads turn independently of the body.
    void setEntityHeadYawCallback(std::function<void(const ::network::packet::s2c::play::EntitySetHeadYawS2CPacket&)> callback);
    // Entity status events (Java EntityStatusS2CPacket 0x1B); statuses
    // 2/33/36/37/44 mark the entity as hurt for the red damage flash.
    void setEntityStatusCallback(std::function<void(const ::network::packet::s2c::play::EntityStatusS2CPacket&)> callback);
    void setEntitySpawnCallback(std::function<void(const ::network::packet::s2c::play::EntitySpawnS2CPacket&)> callback);
    void setEntityDespawnCallback(std::function<void(const ::network::packet::s2c::play::EntityDespawnS2CPacket&)> callback);
    void setInventorySlotUpdateCallback(std::function<void(int, const inventory::ItemStack&)> callback);
    void setHeldItemChangeCallback(std::function<void(int)> callback);
    void setHealthUpdateCallback(std::function<void(float, int, float, int)> callback);
    void setExperienceUpdateCallback(std::function<void(float, int, int)> callback);
    void setDroppedItemSpawnCallback(std::function<void(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket&)> callback);
    void setExperienceOrbSpawnCallback(std::function<void(const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket&)> callback);
    // ItemFrameEntity tracked data (held item + rotation) decoded from
    // Java's EntityTrackerUpdateS2CPacket.
    void setItemFrameUpdateCallback(std::function<void(const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket&)> callback);
    void setRemotePlayerSpawnCallback(std::function<void(const ::network::packet::s2c::play::RemotePlayerSpawnS2CPacket&)> callback);
    void setBossBarCallback(std::function<void(const ::network::packet::s2c::play::BossBarS2CPacket&)> callback);
    // Scoreboard + teams (Java ClientboundSetDisplayObjective/SetObjective/
    // SetScore/SetPlayerTeam packets).
    void setScoreboardDisplayCallback(std::function<void(const ::network::packet::s2c::play::ScoreboardDisplayS2CPacket&)> callback);
    void setScoreboardObjectiveCallback(std::function<void(const ::network::packet::s2c::play::ScoreboardObjectiveS2CPacket&)> callback);
    void setScoreboardScoreCallback(std::function<void(const ::network::packet::s2c::play::ScoreboardScoreS2CPacket&)> callback);
    void setTeamsCallback(std::function<void(const ::network::packet::s2c::play::TeamsS2CPacket&)> callback);
    void setOpenChestCallback(std::function<void(const ::network::packet::s2c::play::OpenChestS2CPacket&)> callback);
    void setOpenCraftingCallback(std::function<void(const ::network::packet::s2c::play::OpenCraftingTableS2CPacket&)> callback);
    void setCraftingResultCallback(std::function<void(const ::network::packet::s2c::play::CraftingResultS2CPacket&)> callback);
    void setCraftingCursorCallback(std::function<void(const ::network::packet::s2c::play::CraftingCursorS2CPacket&)> callback);
    // Villager trading (private protocol): merchant offer list + level.
    void setOpenMerchantCallback(std::function<void(const ::network::packet::s2c::play::OpenMerchantS2CPacket&)> callback);
    void setOpenEnchantingCallback(std::function<void(const ::network::packet::s2c::play::OpenEnchantingTableS2CPacket&)> callback);
    // Written-book reader: server asks the client to open BookScreen for
    // the written_book in the given hand (Java OpenWrittenBookS2CPacket).
    void setOpenWrittenBookCallback(std::function<void(const ::network::packet::s2c::play::OpenWrittenBookS2CPacket&)> callback);
    // Per-entity visual variant (private protocol): villager profession
    // skin suffix, sent on spawn and on profession change.
    void setEntityVariantCallback(std::function<void(const ::network::packet::s2c::play::EntityVariantS2CPacket&)> callback);
    void setEntityEmoteCallback(std::function<void(const ::network::packet::s2c::play::EntityEmoteS2CPacket&)> callback);
    // Vehicle passenger sync (private protocol, Java EntityPassengers):
    // vehicleId is the ridden entity, -1 = the player dismounted.
    void setPassengersCallback(std::function<void(const ::network::packet::s2c::play::SetPassengersS2CPacket&)> callback);
    // LivingEntity.takeKnockback for the local player (private protocol):
    // attacker-minus-player delta + speed; applied on the client tick.
    void setPlayerKnockbackCallback(std::function<void(const ::network::packet::s2c::play::PlayerKnockbackS2CPacket&)> callback);
    // Fired when the server switches the player's dimension (portal travel);
    // the client must swap its world snapshot before later packets arrive.
    void setDimensionChangeCallback(std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> callback);
    // Container GUI sync: Inventory/ContainerSlotUpdate packets with a
    // non-zero syncId carry raw window slot indices.
    void setContainerInventoryCallback(std::function<void(int, const std::vector<std::pair<int, inventory::ItemStack>>&)> callback);
    // (syncId, windowSlot, stack) — syncId lets the screen route updates
    // when several containers could be open.
    void setContainerSlotUpdateCallback(std::function<void(int, int, const inventory::ItemStack&)> callback);
    void setContainerCloseCallback(std::function<void(int)> callback);
    // Java ContainerPropertyUpdateS2CPacket (0x15): furnace progress etc.
    void setContainerPropertyUpdateCallback(
        std::function<void(const ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket&)> callback);
    // Explosion knockback for the local player (added to velocity, like Java).
    void setExplosionCallback(std::function<void(const ::network::packet::s2c::play::ExplosionS2CPacket&)> callback);
    // Java ParticleS2CPacket (0x23) and WorldEventS2CPacket (0x22).
    void setParticleCallback(std::function<void(const ::network::packet::s2c::play::ParticleS2CPacket&)> callback);
    void setWorldEventCallback(std::function<void(const ::network::packet::s2c::play::WorldEventS2CPacket&)> callback);
    // Server-side chunk unload; the client drops the terrain for that chunk.
    void setUnloadChunkCallback(std::function<void(const ::network::packet::s2c::play::UnloadChunkS2CPacket&)> callback);
    // Player list entries: names + skin texture URLs keyed by profile UUID.
    void setPlayerListCallback(std::function<void(const ::network::packet::s2c::play::PlayerListS2CPacket&)> callback);
    // Per-entity equipment (armor + held items) keyed by Java EquipmentSlot ordinal.
    void setEntityEquipmentCallback(std::function<void(const ::network::packet::s2c::play::EntityEquipmentS2CPacket&)> callback);
    // Filled-map pixel updates (Java MapUpdateS2CPacket).
    void setMapUpdateCallback(std::function<void(const ::network::packet::s2c::play::MapUpdateS2CPacket&)> callback);
    // Server-pushed player statistics (Java StatisticsS2CPacket 0x07, the
    // reply to ClientStatusC2SPacket REQUEST_STATS).
    void setStatisticsCallback(std::function<void(const ::network::packet::s2c::play::StatisticsS2CPacket&)> callback);
    // World time sync (Java WorldTimeUpdateS2CPacket 0x4B).
    void setWorldTimeCallback(std::function<void(std::int64_t time, std::int64_t timeOfDay)> callback);
    // Weather game events (Java GameStateChange reasons 1/2/7/8): reason is
    // the raw event id, value the float payload (rain/thunder gradient).
    void setWeatherCallback(std::function<void(int reason, float value)> callback);
    // Advancement registry sync (Java ClientboundUpdateAdvancementsPacket
    // 0x57) and server-driven tab selection (0x3C).
    void setAdvancementsCallback(std::function<void(const ::network::packet::s2c::play::AdvancementsS2CPacket&)> callback);
    void setSelectAdvancementTabCallback(std::function<void(bool hasTab, const std::string& tabId)> callback);

private:
    SendPacketCallback sendPacket_;
    std::function<void(const std::string&, const std::string&)> chatMessageCallback_;
    std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int)> chunkDataCallback_;
    std::function<void(double, double, double, float, float, int)> playerPositionCallback_;
    std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> gameJoinCallback_;
    std::function<void(const ::network::packet::s2c::play::BlockUpdateS2CPacket&)> blockUpdateCallback_;
    std::function<void(int)> gameModeCallback_;
    std::function<void(float)> gameWonCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityDamageS2CPacket&)> entityDamageCallback_;
    std::function<void(int itemId, int cooldown)> cooldownUpdateCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityPositionS2CPacket&)> entityPositionCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityVelocityS2CPacket&)> entityVelocityCallback_;
    std::function<void(const ::network::packet::s2c::play::EntitySetHeadYawS2CPacket&)> entityHeadYawCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityStatusS2CPacket&)> entityStatusCallback_;
    std::function<void(const ::network::packet::s2c::play::StatisticsS2CPacket&)> statisticsCallback_;
    std::function<void(std::int64_t, std::int64_t)> worldTimeCallback_;
    std::function<void(int, float)> weatherCallback_;
    std::function<void(const ::network::packet::s2c::play::EntitySpawnS2CPacket&)> entitySpawnCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityDespawnS2CPacket&)> entityDespawnCallback_;
    std::function<void(int, const inventory::ItemStack&)> inventorySlotUpdateCallback_;
    std::function<void(int)> heldItemChangeCallback_;
    std::function<void(float, int, float, int)> healthUpdateCallback_;
    std::function<void(float, int, int)> experienceUpdateCallback_;
    std::function<void(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket&)> droppedItemSpawnCallback_;
    std::function<void(const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket&)> experienceOrbSpawnCallback_;
    std::function<void(const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket&)> itemFrameUpdateCallback_;
    std::function<void(const ::network::packet::s2c::play::RemotePlayerSpawnS2CPacket&)> remotePlayerSpawnCallback_;
    std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> dimensionChangeCallback_;
    std::function<void(const ::network::packet::s2c::play::BossBarS2CPacket&)> bossBarCallback_;
    std::function<void(const ::network::packet::s2c::play::ScoreboardDisplayS2CPacket&)> scoreboardDisplayCallback_;
    std::function<void(const ::network::packet::s2c::play::ScoreboardObjectiveS2CPacket&)> scoreboardObjectiveCallback_;
    std::function<void(const ::network::packet::s2c::play::ScoreboardScoreS2CPacket&)> scoreboardScoreCallback_;
    std::function<void(const ::network::packet::s2c::play::TeamsS2CPacket&)> teamsCallback_;
    std::function<void(const ::network::packet::s2c::play::OpenChestS2CPacket&)> openChestCallback_;
    std::function<void(const ::network::packet::s2c::play::OpenCraftingTableS2CPacket&)> openCraftingCallback_;
    std::function<void(const ::network::packet::s2c::play::CraftingResultS2CPacket&)> craftingResultCallback_;
    std::function<void(const ::network::packet::s2c::play::CraftingCursorS2CPacket&)> craftingCursorCallback_;
    std::function<void(const ::network::packet::s2c::play::OpenMerchantS2CPacket&)> openMerchantCallback_;
    std::function<void(const ::network::packet::s2c::play::OpenEnchantingTableS2CPacket&)> openEnchantingCallback_;
    std::function<void(const ::network::packet::s2c::play::OpenWrittenBookS2CPacket&)> openWrittenBookCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityVariantS2CPacket&)> entityVariantCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityEmoteS2CPacket&)> entityEmoteCallback_;
    std::function<void(const ::network::packet::s2c::play::SetPassengersS2CPacket&)> passengersCallback_;
    std::function<void(const ::network::packet::s2c::play::PlayerKnockbackS2CPacket&)> playerKnockbackCallback_;
    std::function<void(int, const std::vector<std::pair<int, inventory::ItemStack>>&)> containerInventoryCallback_;
    std::function<void(int, int, const inventory::ItemStack&)> containerSlotUpdateCallback_;
    std::function<void(int)> containerCloseCallback_;
    std::function<void(const ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket&)> containerPropertyUpdateCallback_;
    std::function<void(const ::network::packet::s2c::play::ExplosionS2CPacket&)> explosionCallback_;
    std::function<void(const ::network::packet::s2c::play::ParticleS2CPacket&)> particleCallback_;
    std::function<void(const ::network::packet::s2c::play::WorldEventS2CPacket&)> worldEventCallback_;
    std::function<void(const ::network::packet::s2c::play::UnloadChunkS2CPacket&)> unloadChunkCallback_;
    std::function<void(const ::network::packet::s2c::play::PlayerListS2CPacket&)> playerListCallback_;
    std::function<void(const ::network::packet::s2c::play::EntityEquipmentS2CPacket&)> equipmentCallback_;
    std::function<void(const ::network::packet::s2c::play::MapUpdateS2CPacket&)> mapUpdateCallback_;
    std::function<void(const ::network::packet::s2c::play::AdvancementsS2CPacket&)> advancementsCallback_;
    std::function<void(bool, const std::string&)> selectAdvancementTabCallback_;
    bool vanillaJavaProtocol_ = false;

    std::mutex commandTreeMutex_;
    std::shared_ptr<const ::network::packet::s2c::play::CommandTreeS2CPacket> commandTree_;

    struct PendingChunk {
        int chunkX;
        int chunkZ;
        std::vector<std::uint16_t> blocks;
        std::vector<std::uint8_t> biomes;
        int dimension;
    };
    std::mutex pendingChunksMutex_;
    std::deque<PendingChunk> pendingChunks_;

    std::mutex commandSuggestionsMutex_;
    std::optional<CommandSuggestionsResult> commandSuggestionsResult_;

    bool inputBuffering_ = false;
    std::deque<std::unique_ptr<::network::Packet>> inputBuffer_;
};

} // namespace client::network
