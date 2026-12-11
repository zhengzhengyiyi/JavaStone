#include "network/PacketRegistry.h"
#include "network/NetworkState.h"

#include "network/packet/HandshakeC2SPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"
#include "network/packet/AdvancementPackets.h"
#include "network/packet/AdvancementTabC2SPacket.h"

// Additional packets for multiplayer (following Java structure)
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/KeepAliveC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/packet/ClientSettingsC2SPacket.h"
#include "network/packet/TeleportConfirmC2SPacket.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/s2c/play/ParticleS2CPacket.h"
#include "network/packet/s2c/play/WorldEventS2CPacket.h"
#include "network/packet/GameStateChangeS2CPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/SetChestSlotC2SPacket.h"
#include "network/packet/CloseContainerC2SPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/SetCraftingSlotC2SPacket.h"
#include "network/packet/CraftResultC2SPacket.h"
#include "network/packet/DropItemStackC2SPacket.h"
#include "network/packet/RenameItemC2SPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/MerchantTradeC2SPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/SetEnchantingSlotC2SPacket.h"
#include "network/packet/EnchantItemC2SPacket.h"
#include "network/packet/BookUpdateC2SPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/SetPassengersS2CPacket.h"
#include "network/packet/PlayerKnockbackS2CPacket.h"
#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/packet/VehicleMoveC2SPacket.h"
#include "network/packet/PlayerInputC2SPacket.h"

namespace network {

void initializePacketRegistry() {
    auto& registry = NetworkStateRegistry::getInstance();

    // HANDSHAKING state
    registry.registerPacket(NetworkState::HANDSHAKING, NetworkSide::SERVERBOUND, 0x00,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::handshake::HandshakeC2SPacket>();
        });

    // LOGIN state
    registry.registerPacket(NetworkState::LOGIN, NetworkSide::SERVERBOUND, 0x00,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::login::LoginHelloC2SPacket>();
        });

    registry.registerPacket(NetworkState::LOGIN, NetworkSide::CLIENTBOUND, 0x02,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::login::LoginSuccessS2CPacket>();
        });

    // PLAY state - CLIENTBOUND
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x25,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::GameJoinS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x21,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ChunkDataS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ChatMessageS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::GameStateChangeS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x35,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::PlayerPositionLookS2CPacket>();
        });

    // Additional CLIENTBOUND packets for multiplayer
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x00,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntitySpawnS2CPacket>();
        });

    // Private C++ extension: streams passive-animal positions to the client.
    // 0x26 is avoided because it collides with GameJoinS2CPacket's id space.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x7C,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityPositionS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x47,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ExperienceBarUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x48,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::HealthUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x20,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::KeepAliveS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0B,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::BlockUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x16,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        });

    // Internal entity state response used by the local/dedicated animal combat implementation.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x7D,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityDamageS2CPacket>();
        });

    // Private C++ extension: authoritative entity despawn (death or left the
    // server's active radius). 0x7F follows the other private extensions.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x7F,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityDespawnS2CPacket>();
        });

    // Private C++ extension: dropped item entity spawn (loot drops).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x49,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::DroppedItemSpawnS2CPacket>();
        });

    // Private C++ extension: dimension change (portal travel). Mirrors the
    // dimension field of Java's PlayerRespawnS2CPacket.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x80,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::DimensionChangeS2CPacket>();
        });

    // Boss bar lifecycle (Java ClientboundBossBarPacket). 0x5D is free in
    // the clientbound table.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x5D,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::BossBarS2CPacket>();
        });

    // Private C++ extension: open a chest container with its 27 slots.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x81,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::OpenChestS2CPacket>();
        });

    // Private C++ extensions: crafting-table container (3x3 grid + result).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x82,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::OpenCraftingTableS2CPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x83,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::CraftingResultS2CPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x84,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::CraftingCursorS2CPacket>();
        });

    // Private C++ extension: container property sync (furnace burn/cook
    // progress, anvil level cost). 0x8C follows the other private ids.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x8C,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
        });

    // Private C++ extension: villager merchant offers (open + refresh).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x8D,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::OpenMerchantS2CPacket>();
        });

    // Private C++ extension: per-entity visual variant (villager
    // profession skin). 0x8E follows the other private ids.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x8E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityVariantS2CPacket>();
        });

    // Private C++ extension: entity emote (villager trade rejection
    // head-roll, Java sayNo()). 0x8F follows the other private ids.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x8F,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityEmoteS2CPacket>();
        });

    // Private C++ extension: enchanting-table container (item+lapis slots,
    // three generated offers). 0x90 follows the other private ids.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x90,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::OpenEnchantingTableS2CPacket>();
        });

    // Private C++ extension: written-book reader open (hand payload).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x91,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::OpenWrittenBookS2CPacket>();
        });

    // Private C++ extension: status-effect list sync (/effect, clouds).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x92,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::StatusEffectsS2CPacket>();
        });

    // Private C++ extension: vehicle passenger sync (Java
    // EntityPassengersS2CPacket) — vehicleId -1 = player dismounted.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x93,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::SetPassengersS2CPacket>();
        });

    // Private C++ extension: LivingEntity.takeKnockback for the local
    // player — the client applies the velocity math itself.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x94,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::PlayerKnockbackS2CPacket>();
        });

    // Private C++ extension: Java ExperienceOrbSpawnS2CPacket — spawns a
    // client-side XP orb view (position updates reuse EntityPosition,
    // removal EntityDespawn).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x95,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ExperienceOrbSpawnS2CPacket>();
        });

    // Java CooldownUpdateS2CPacket — real protocol id 0x17.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x17,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::CooldownUpdateS2CPacket>();
        });

    // Java WorldEventS2CPacket (0x22) — block-break crack particles,
    // piston heads, and other one-shot world events.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x22,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::WorldEventS2CPacket>();
        });

    // Java ParticleS2CPacket (0x23) — all server-driven particles.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x23,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ParticleS2CPacket>();
        });

    // PLAY state - SERVERBOUND
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x03,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::ChatMessageC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerInteractEntityC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x05,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::ClientSettingsC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1B,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::ClientCommandC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x00,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::TeleportConfirmC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0F,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::KeepAliveC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2C,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerInteractBlockC2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2D,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerInteractItemC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1A,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerActionC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x23,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::UpdateSelectedSlotC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x14,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x11,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_PositionOnly>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x13,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_LookOnly>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x12,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_Both>();
        });

    // Private C++ extension. Vanilla Java has no RequestChunks packet at 0x18;
    // that ID is CraftRequestC2SPacket in the reference protocol.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x7E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::RequestChunksC2SPacket>();
        });

    // Private C++ extension for inventory slot synchronization.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x7F,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::SetInventorySlotC2SPacket>();
        });

    // Private C++ extensions for chest containers.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x80,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::SetChestSlotC2SPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x81,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::CloseContainerC2SPacket>();
        });

    // Private C++ extensions for the crafting-table container.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x82,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::SetCraftingSlotC2SPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x83,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::CraftResultC2SPacket>();
        });

    // Private C++ extension: drop a cursor/slot stack as an item entity.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x84,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::DropItemStackC2SPacket>();
        });

    // Java RenameItemC2SPacket (serverbound 0x1E): anvil name-field text.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::RenameItemC2SPacket>();
        });

    // Private C++ extension: execute a villager trade offer.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x85,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::MerchantTradeC2SPacket>();
        });

    // Private C++ extensions: enchanting-table slot sync + offer click.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x86,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::SetEnchantingSlotC2SPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x87,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::EnchantItemC2SPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x88,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::BookUpdateC2SPacket>();
        });

    // Bundled Java NetworkState reference catalog. Entries below are comments
    // only: do not activate them until their packet classes/codecs exist.
    // IDs are Java's ordinal IDs per state and direction; reconcile the active
    // C++ registrations above before using this as a vanilla-compatible map.

    // STATUS - SERVERBOUND / CLIENTBOUND
    // registry.registerPacket(NetworkState::STATUS, NetworkSide::SERVERBOUND, 0x00, [] { return std::make_unique<packet::c2s::status::QueryRequestC2SPacket>(); });
    // registry.registerPacket(NetworkState::STATUS, NetworkSide::CLIENTBOUND, 0x00, [] { return std::make_unique<packet::s2c::status::QueryResponseS2CPacket>(); });
    // registry.registerPacket(NetworkState::STATUS, NetworkSide::SERVERBOUND, 0x01, [] { return std::make_unique<packet::c2s::status::QueryPingC2SPacket>(); });
    // registry.registerPacket(NetworkState::STATUS, NetworkSide::CLIENTBOUND, 0x01, [] { return std::make_unique<packet::s2c::status::QueryPongS2CPacket>(); });

    // LOGIN - CLIENTBOUND (already-active entries are included as reference)
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::CLIENTBOUND, 0x00, [] { return std::make_unique<packet::s2c::login::LoginDisconnectS2CPacket>(); });
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::CLIENTBOUND, 0x01, [] { return std::make_unique<packet::s2c::login::LoginHelloS2CPacket>(); });
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::CLIENTBOUND, 0x02, [] { return std::make_unique<packet::s2c::login::LoginSuccessS2CPacket>(); });
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::CLIENTBOUND, 0x03, [] { return std::make_unique<packet::s2c::login::LoginCompressionS2CPacket>(); });
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::CLIENTBOUND, 0x04, [] { return std::make_unique<packet::s2c::login::LoginQueryRequestS2CPacket>(); });

    // LOGIN - SERVERBOUND (already-active entries are included as reference)
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::SERVERBOUND, 0x00, [] { return std::make_unique<packet::c2s::login::LoginHelloC2SPacket>(); });
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::SERVERBOUND, 0x01, [] { return std::make_unique<packet::c2s::login::LoginKeyC2SPacket>(); });
    // registry.registerPacket(NetworkState::LOGIN, NetworkSide::SERVERBOUND, 0x02, [] { return std::make_unique<packet::c2s::login::LoginQueryResponseC2SPacket>(); });

    // PLAY - CLIENTBOUND (IDs follow minecraftsource/net/minecraft/network/NetworkState.java)
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x00, [] { return std::make_unique<packet::s2c::play::EntitySpawnS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x01, [] { return std::make_unique<packet::s2c::play::ExperienceOrbSpawnS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x02, [] { return std::make_unique<packet::s2c::play::EntitySpawnGlobalS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x03, [] { return std::make_unique<packet::s2c::play::MobSpawnS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x04, [] { return std::make_unique<packet::s2c::play::PaintingSpawnS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x05, [] { return std::make_unique<packet::s2c::play::PlayerSpawnS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x06, [] { return std::make_unique<packet::s2c::play::EntityAnimationS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x07, [] { return std::make_unique<packet::s2c::play::StatisticsS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x08, [] { return std::make_unique<packet::s2c::play::BlockBreakingProgressS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x09, [] { return std::make_unique<packet::s2c::play::BlockEntityUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0A, [] { return std::make_unique<packet::s2c::play::BlockActionS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0B, [] { return std::make_unique<packet::s2c::play::BlockUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0C, [] { return std::make_unique<packet::s2c::play::BossBarS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0D, [] { return std::make_unique<packet::s2c::play::DifficultyS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0E, [] { return std::make_unique<packet::s2c::play::ChatMessageS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0F, [] { return std::make_unique<packet::s2c::play::ChunkDeltaUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x10, [] { return std::make_unique<packet::s2c::play::CommandSuggestionsS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x11, [] { return std::make_unique<packet::s2c::play::CommandTreeS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x12, [] { return std::make_unique<packet::s2c::play::ConfirmGuiActionS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x13, [] { return std::make_unique<packet::s2c::play::CloseContainerS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x14, [] { return std::make_unique<packet::s2c::play::InventoryS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x15, [] { return std::make_unique<packet::s2c::play::ContainerPropertyUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x16, [] { return std::make_unique<packet::s2c::play::ContainerSlotUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x17, [] { return std::make_unique<packet::s2c::play::CooldownUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x18, [] { return std::make_unique<packet::s2c::play::CustomPayloadS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x19, [] { return std::make_unique<packet::s2c::play::PlaySoundIdS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1A, [] { return std::make_unique<packet::s2c::play::DisconnectS2CPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1B,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityStatusS2CPacket>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1C,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ExplosionS2CPacket>();
        });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1D, [] { return std::make_unique<packet::s2c::play::UnloadChunkS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1E, [] { return std::make_unique<packet::s2c::play::GameStateChangeS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1F, [] { return std::make_unique<packet::s2c::play::OpenHorseContainerS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x20, [] { return std::make_unique<packet::s2c::play::KeepAliveS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x21, [] { return std::make_unique<packet::s2c::play::ChunkDataS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x22, [] { return std::make_unique<packet::s2c::play::WorldEventS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x23, [] { return std::make_unique<packet::s2c::play::ParticleS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x24, [] { return std::make_unique<packet::s2c::play::LightUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x25, [] { return std::make_unique<packet::s2c::play::GameJoinS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x26, [] { return std::make_unique<packet::s2c::play::MapUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x27, [] { return std::make_unique<packet::s2c::play::SetTradeOffersS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x28, [] { return std::make_unique<packet::s2c::play::EntityS2CPacket::MoveRelative>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x29, [] { return std::make_unique<packet::s2c::play::EntityS2CPacket::RotateAndMoveRelative>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x2A, [] { return std::make_unique<packet::s2c::play::EntityS2CPacket::Rotate>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x2B, [] { return std::make_unique<packet::s2c::play::EntityS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x2C, [] { return std::make_unique<packet::s2c::play::VehicleMoveS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x2D, [] { return std::make_unique<packet::s2c::play::OpenWrittenBookS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x2E, [] { return std::make_unique<packet::s2c::play::OpenContainerS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x2F, [] { return std::make_unique<packet::s2c::play::SignEditorOpenS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x30, [] { return std::make_unique<packet::s2c::play::CraftFailedResponseS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x31, [] { return std::make_unique<packet::s2c::play::PlayerAbilitiesS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x32, [] { return std::make_unique<packet::s2c::play::CombatEventS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x33, [] { return std::make_unique<packet::s2c::play::PlayerListS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x34, [] { return std::make_unique<packet::s2c::play::LookAtS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x35, [] { return std::make_unique<packet::s2c::play::PlayerPositionLookS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x36, [] { return std::make_unique<packet::s2c::play::UnlockRecipesS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x37, [] { return std::make_unique<packet::s2c::play::EntitiesDestroyS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x38, [] { return std::make_unique<packet::s2c::play::RemoveEntityStatusEffectS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x39, [] { return std::make_unique<packet::s2c::play::ResourcePackSendS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x3A, [] { return std::make_unique<packet::s2c::play::PlayerRespawnS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x3B, [] { return std::make_unique<packet::s2c::play::EntitySetHeadYawS2CPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x3C, [] { return std::make_unique<packet::s2c::play::SelectAdvancementTabS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x3D, [] { return std::make_unique<packet::s2c::play::WorldBorderS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x3E, [] { return std::make_unique<packet::s2c::play::SetCameraEntityS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x3F, [] { return std::make_unique<packet::s2c::play::HeldItemChangeS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x40, [] { return std::make_unique<packet::s2c::play::ChunkRenderDistanceCenterS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x41, [] { return std::make_unique<packet::s2c::play::ChunkLoadDistanceS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x42, [] { return std::make_unique<packet::s2c::play::ScoreboardDisplayS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x43, [] { return std::make_unique<packet::s2c::play::EntityTrackerUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x44, [] { return std::make_unique<packet::s2c::play::EntityAttachS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x45, [] { return std::make_unique<packet::s2c::play::EntityVelocityUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x46, [] { return std::make_unique<packet::s2c::play::EntityEquipmentUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x47, [] { return std::make_unique<packet::s2c::play::ExperienceBarUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x48, [] { return std::make_unique<packet::s2c::play::HealthUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x49, [] { return std::make_unique<packet::s2c::play::ScoreboardObjectiveUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4A, [] { return std::make_unique<packet::s2c::play::EntityPassengersSetS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4B, [] { return std::make_unique<packet::s2c::play::TeamS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4C, [] { return std::make_unique<packet::s2c::play::ScoreboardPlayerUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4D, [] { return std::make_unique<packet::s2c::play::PlayerSpawnPositionS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4E, [] { return std::make_unique<packet::s2c::play::WorldTimeUpdateS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4F, [] { return std::make_unique<packet::s2c::play::TitleS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x50, [] { return std::make_unique<packet::s2c::play::PlaySoundFromEntityS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x51, [] { return std::make_unique<packet::s2c::play::PlaySoundS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x52, [] { return std::make_unique<packet::s2c::play::StopSoundS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x53, [] { return std::make_unique<packet::s2c::play::PlayerListHeaderS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x54, [] { return std::make_unique<packet::s2c::play::TagQueryResponseS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x55, [] { return std::make_unique<packet::s2c::play::ItemPickupAnimationS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x56, [] { return std::make_unique<packet::s2c::play::EntityPositionS2CPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x57, [] { return std::make_unique<packet::s2c::play::AdvancementsS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x58, [] { return std::make_unique<packet::s2c::play::EntityAttributesS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x59, [] { return std::make_unique<packet::s2c::play::EntityStatusEffectS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x5A, [] { return std::make_unique<packet::s2c::play::SynchronizeRecipesS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x5B, [] { return std::make_unique<packet::s2c::play::SynchronizeTagsS2CPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x5C, [] { return std::make_unique<packet::s2c::play::PlayerActionResponseS2CPacket>(); });

    // PLAY - SERVERBOUND (IDs follow minecraftsource/net/minecraft/network/NetworkState.java)
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x00, [] { return std::make_unique<packet::c2s::play::TeleportConfirmC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x01, [] { return std::make_unique<packet::c2s::play::QueryBlockNbtC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x02, [] { return std::make_unique<packet::c2s::play::UpdateDifficultyC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x03, [] { return std::make_unique<packet::c2s::play::ChatMessageC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x04, [] { return std::make_unique<packet::c2s::play::ClientStatusC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x05, [] { return std::make_unique<packet::c2s::play::ClientSettingsC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x06, [] { return std::make_unique<packet::c2s::play::RequestCommandCompletionsC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x07, [] { return std::make_unique<packet::c2s::play::ConfirmGuiActionC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x08, [] { return std::make_unique<packet::c2s::play::ButtonClickC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x09, [] { return std::make_unique<packet::c2s::play::ClickWindowC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0A, [] { return std::make_unique<packet::c2s::play::GuiCloseC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0B, [] { return std::make_unique<packet::c2s::play::CustomPayloadC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0C, [] { return std::make_unique<packet::c2s::play::BookUpdateC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0D, [] { return std::make_unique<packet::c2s::play::QueryEntityNbtC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0E, [] { return std::make_unique<packet::c2s::play::PlayerInteractEntityC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x0F, [] { return std::make_unique<packet::c2s::play::KeepAliveC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x10, [] { return std::make_unique<packet::c2s::play::UpdateDifficultyLockC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x11, [] { return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket::PositionOnly>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x12, [] { return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket::Both>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x13, [] { return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket::LookOnly>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x14, [] { return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x15, [] { return std::make_unique<packet::c2s::play::VehicleMoveC2SPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x16, [] { return std::make_unique<packet::c2s::play::BoatPaddleStateC2SPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1C, [] { return std::make_unique<packet::c2s::play::PlayerInputC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x17, [] { return std::make_unique<packet::c2s::play::PickFromInventoryC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x18, [] { return std::make_unique<packet::c2s::play::CraftRequestC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x19, [] { return std::make_unique<packet::c2s::play::UpdatePlayerAbilitiesC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1A, [] { return std::make_unique<packet::c2s::play::PlayerActionC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1B, [] { return std::make_unique<packet::c2s::play::ClientCommandC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1D, [] { return std::make_unique<packet::c2s::play::RecipeBookDataC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1E, [] { return std::make_unique<packet::c2s::play::RenameItemC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x1F, [] { return std::make_unique<packet::c2s::play::ResourcePackStatusC2SPacket>(); });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x20, [] { return std::make_unique<packet::c2s::play::AdvancementTabC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x21, [] { return std::make_unique<packet::c2s::play::SelectVillagerTradeC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x22, [] { return std::make_unique<packet::c2s::play::UpdateBeaconC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x23, [] { return std::make_unique<packet::c2s::play::UpdateSelectedSlotC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x24, [] { return std::make_unique<packet::c2s::play::UpdateCommandBlockC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x25, [] { return std::make_unique<packet::c2s::play::UpdateCommandBlockMinecartC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x26, [] { return std::make_unique<packet::c2s::play::CreativeInventoryActionC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x27, [] { return std::make_unique<packet::c2s::play::UpdateJigsawC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x28, [] { return std::make_unique<packet::c2s::play::UpdateStructureBlockC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x29, [] { return std::make_unique<packet::c2s::play::UpdateSignC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2A, [] { return std::make_unique<packet::c2s::play::HandSwingC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2B, [] { return std::make_unique<packet::c2s::play::SpectatorTeleportC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2C, [] { return std::make_unique<packet::c2s::play::PlayerInteractBlockC2SPacket>(); });
    // registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2D, [] { return std::make_unique<packet::c2s::play::PlayerInteractItemC2SPacket>(); });

    // HANDSHAKING - SERVERBOUND
    // registry.registerPacket(NetworkState::HANDSHAKING, NetworkSide::SERVERBOUND, 0x00, [] { return std::make_unique<packet::c2s::handshake::HandshakeC2SPacket>(); });
}

} // namespace network
