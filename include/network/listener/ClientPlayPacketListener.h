#pragma once
#include "network/listener/PacketListener.h"

namespace network::packet { class DisconnectS2CPacket; }
namespace network::packet::s2c::play {
class AdvancementsS2CPacket;
class BlockUpdateS2CPacket;
class BossBarS2CPacket;
class ChatMessageS2CPacket;
class ChunkDataS2CPacket;
class CloseContainerS2CPacket;
class CommandSuggestionsS2CPacket;
class CommandTreeS2CPacket;
class ConfirmGuiActionS2CPacket;
class ContainerPropertyUpdateS2CPacket;
class ContainerSlotUpdateS2CPacket;
class CooldownUpdateS2CPacket;
class CraftingCursorS2CPacket;
class CraftingResultS2CPacket;
class DimensionChangeS2CPacket;
class DroppedItemSpawnS2CPacket;
class EntitiesDestroyS2CPacket;
class EntityDamageS2CPacket;
class EntityDespawnS2CPacket;
class EntityEmoteS2CPacket;
class EntityEquipmentS2CPacket;
class EntityPositionS2CPacket;
class EntitySetHeadYawS2CPacket;
class EntitySpawnS2CPacket;
class EntityStatusS2CPacket;
class EntityVariantS2CPacket;
class EntityBeamTargetS2CPacket;
class EntityVelocityS2CPacket;
class ExperienceBarUpdateS2CPacket;
class ExperienceOrbSpawnS2CPacket;
class ExplosionS2CPacket;
class GameJoinS2CPacket;
class GameStateChangeS2CPacket;
class HealthUpdateS2CPacket;
class HeldItemChangeS2CPacket;
class InventoryS2CPacket;
class ItemFrameUpdateS2CPacket;
class KeepAliveS2CPacket;
class MapUpdateS2CPacket;
class OpenChestS2CPacket;
class OpenCraftingTableS2CPacket;
class OpenEnchantingTableS2CPacket;
class OpenMerchantS2CPacket;
class OpenWrittenBookS2CPacket;
class ParticleS2CPacket;
class PlayerKnockbackS2CPacket;
class PlayerListS2CPacket;
class PlayerPositionLookS2CPacket;
class RemotePlayerSpawnS2CPacket;
class ResourcePackSendS2CPacket;
class ScoreboardDisplayS2CPacket;
class ScoreboardObjectiveS2CPacket;
class ScoreboardScoreS2CPacket;
class SelectAdvancementTabS2CPacket;
class SetPassengersS2CPacket;
class StatisticsS2CPacket;
class StatusEffectsS2CPacket;
class TeamsS2CPacket;
class UnloadChunkS2CPacket;
class WorldEventS2CPacket;
class WorldTimeUpdateS2CPacket;
} // namespace network::packet::s2c::play

namespace network::listener {

/**
 * Client-side play packet listener
 * Mirrors net.minecraft.network.listener.ClientPlayPacketListener —
 * one method per S2C play packet the client dispatches. Implemented by
 * ClientPlayNetworkHandler; packets without a dedicated method route to
 * UI callbacks registered on the handler.
 */
class ClientPlayPacketListener : public PacketListener {
public:
    virtual ~ClientPlayPacketListener() = default;

    virtual void onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) = 0;
    virtual void onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) = 0;
    virtual void onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) = 0;
    virtual void onPlayerPositionLook(const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) = 0;
    virtual void onBlockUpdate(const ::network::packet::s2c::play::BlockUpdateS2CPacket& packet) = 0;
    virtual void onGameStateChange(const ::network::packet::s2c::play::GameStateChangeS2CPacket& packet) = 0;
    virtual void onEntityDamage(const ::network::packet::s2c::play::EntityDamageS2CPacket& packet) = 0;
    virtual void onCooldownUpdate(const ::network::packet::s2c::play::CooldownUpdateS2CPacket& packet) = 0;
    virtual void onEntityPosition(const ::network::packet::s2c::play::EntityPositionS2CPacket& packet) = 0;
    virtual void onEntityVelocity(const ::network::packet::s2c::play::EntityVelocityS2CPacket& packet) = 0;
    virtual void onEntitySetHeadYaw(const ::network::packet::s2c::play::EntitySetHeadYawS2CPacket& packet) = 0;
    virtual void onEntityStatus(const ::network::packet::s2c::play::EntityStatusS2CPacket& packet) = 0;
    virtual void onStatistics(const ::network::packet::s2c::play::StatisticsS2CPacket& packet) = 0;
    virtual void onWorldTimeUpdate(const ::network::packet::s2c::play::WorldTimeUpdateS2CPacket& packet) = 0;
    virtual void onEntitySpawn(const ::network::packet::s2c::play::EntitySpawnS2CPacket& packet) = 0;
    virtual void onEntityDespawn(const ::network::packet::s2c::play::EntityDespawnS2CPacket& packet) = 0;
    virtual void onEntitiesDestroy(const ::network::packet::s2c::play::EntitiesDestroyS2CPacket& packet) = 0;
    virtual void onInventory(const ::network::packet::s2c::play::InventoryS2CPacket& packet) = 0;
    virtual void onContainerSlotUpdate(const ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket& packet) = 0;
    virtual void onCloseContainer(const ::network::packet::s2c::play::CloseContainerS2CPacket& packet) = 0;
    virtual void onContainerPropertyUpdate(const ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket& packet) = 0;
    virtual void onConfirmGuiAction(const ::network::packet::s2c::play::ConfirmGuiActionS2CPacket& packet) = 0;
    virtual void onCommandTree(const ::network::packet::s2c::play::CommandTreeS2CPacket& packet) = 0;
    virtual void onHeldItemChange(const ::network::packet::s2c::play::HeldItemChangeS2CPacket& packet) = 0;
    virtual void onCommandSuggestions(const ::network::packet::s2c::play::CommandSuggestionsS2CPacket& packet) = 0;
    virtual void onHealthUpdate(const ::network::packet::s2c::play::HealthUpdateS2CPacket& packet) = 0;
    virtual void onExperienceUpdate(const ::network::packet::s2c::play::ExperienceBarUpdateS2CPacket& packet) = 0;
    virtual void onRemotePlayerSpawn(const ::network::packet::s2c::play::RemotePlayerSpawnS2CPacket& packet) = 0;
    virtual void onDroppedItemSpawn(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket& packet) = 0;
    virtual void onExperienceOrbSpawn(const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket& packet) = 0;
    virtual void onItemFrameUpdate(const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket& packet) = 0;
    virtual void onDimensionChange(const ::network::packet::s2c::play::DimensionChangeS2CPacket& packet) = 0;
    virtual void onBossBar(const ::network::packet::s2c::play::BossBarS2CPacket& packet) = 0;
    virtual void onScoreboardDisplay(const ::network::packet::s2c::play::ScoreboardDisplayS2CPacket& packet) = 0;
    virtual void onScoreboardObjective(const ::network::packet::s2c::play::ScoreboardObjectiveS2CPacket& packet) = 0;
    virtual void onScoreboardScore(const ::network::packet::s2c::play::ScoreboardScoreS2CPacket& packet) = 0;
    virtual void onTeams(const ::network::packet::s2c::play::TeamsS2CPacket& packet) = 0;
    virtual void onOpenChest(const ::network::packet::s2c::play::OpenChestS2CPacket& packet) = 0;
    virtual void onOpenCraftingTable(const ::network::packet::s2c::play::OpenCraftingTableS2CPacket& packet) = 0;
    virtual void onCraftingResult(const ::network::packet::s2c::play::CraftingResultS2CPacket& packet) = 0;
    virtual void onCraftingCursor(const ::network::packet::s2c::play::CraftingCursorS2CPacket& packet) = 0;
    virtual void onOpenMerchant(const ::network::packet::s2c::play::OpenMerchantS2CPacket& packet) = 0;
    virtual void onOpenEnchantingTable(const ::network::packet::s2c::play::OpenEnchantingTableS2CPacket& packet) = 0;
    virtual void onOpenWrittenBook(const ::network::packet::s2c::play::OpenWrittenBookS2CPacket& packet) = 0;
    virtual void onEntityVariant(const ::network::packet::s2c::play::EntityVariantS2CPacket& packet) = 0;
    virtual void onEntityBeamTarget(const ::network::packet::s2c::play::EntityBeamTargetS2CPacket& packet) = 0;
    virtual void onEntityEmote(const ::network::packet::s2c::play::EntityEmoteS2CPacket& packet) = 0;
    virtual void onSetPassengers(const ::network::packet::s2c::play::SetPassengersS2CPacket& packet) = 0;
    virtual void onPlayerKnockback(const ::network::packet::s2c::play::PlayerKnockbackS2CPacket& packet) = 0;
    virtual void onExplosion(const ::network::packet::s2c::play::ExplosionS2CPacket& packet) = 0;
    virtual void onUnloadChunk(const ::network::packet::s2c::play::UnloadChunkS2CPacket& packet) = 0;
    virtual void onParticle(const ::network::packet::s2c::play::ParticleS2CPacket& packet) = 0;
    virtual void onWorldEvent(const ::network::packet::s2c::play::WorldEventS2CPacket& packet) = 0;
    virtual void onPlayerList(const ::network::packet::s2c::play::PlayerListS2CPacket& packet) = 0;
    virtual void onEntityEquipment(const ::network::packet::s2c::play::EntityEquipmentS2CPacket& packet) = 0;
    virtual void onMapUpdate(const ::network::packet::s2c::play::MapUpdateS2CPacket& packet) = 0;
    virtual void onAdvancements(const ::network::packet::s2c::play::AdvancementsS2CPacket& packet) = 0;
    virtual void onSelectAdvancementTab(const ::network::packet::s2c::play::SelectAdvancementTabS2CPacket& packet) = 0;
    virtual void onKeepAlive(const ::network::packet::s2c::play::KeepAliveS2CPacket& packet) = 0;
    virtual void onStatusEffects(const ::network::packet::s2c::play::StatusEffectsS2CPacket& packet) = 0;
    virtual void onResourcePackSend(const ::network::packet::s2c::play::ResourcePackSendS2CPacket& packet) = 0;
};

} // namespace network::listener
