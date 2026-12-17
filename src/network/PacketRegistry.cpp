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
#include "network/packet/status/QueryStatusPackets.h"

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
#include "network/packet/EntityVelocityS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "network/packet/ItemFrameUpdateS2CPacket.h"
#include "network/packet/s2c/play/ParticleS2CPacket.h"
#include "network/packet/s2c/play/WorldEventS2CPacket.h"
#include "network/packet/GameStateChangeS2CPacket.h"
#include "network/packet/PlayerAbilitiesS2CPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/TitleS2CPacket.h"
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
#include "network/packet/EntityBeamTargetS2CPacket.h"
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

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x32,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::PlayerPositionLookS2CPacket>();
        });

    // Java PlayerAbilitiesS2CPacket (clientbound 0x31).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x31,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::PlayerAbilitiesS2CPacket>();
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

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1C,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ExplosionS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x1B,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityStatusS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x45,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityVelocityS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4E,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::WorldTimeUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x4A,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ItemFrameUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x54,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::AdvancementsS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x39,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::SelectAdvancementTabS2CPacket>();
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

    // Private C++ extension: Java ClientboundSetTitleTextPacket — title,
    // subtitle, actionbar, times, clear and reset overlays.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x95,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::TitleS2CPacket>();
        });

    // Private C++ extension: Java ExperienceOrbSpawnS2CPacket — spawns a
    // client-side XP orb view (position updates reuse EntityPosition,
    // removal EntityDespawn).
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x01,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ExperienceOrbSpawnS2CPacket>();
        });

    // Private C++ extension: EndCrystalEntity.BEAM_TARGET tracked data
    // (dragon respawn sequence). 0x96 follows the other private ids.
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x96,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::EntityBeamTargetS2CPacket>();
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

    // NOTE: the local (integrated-server) protocol keys packets by each
    // class's own getId(). These ids intentionally differ from Java's
    // serverbound ids — remote Java servers go through JavaClientTranslator,
    // which does not use this registry.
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

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x21,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::UpdateSelectedSlotC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x11,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_PositionOnly>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x12,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_Both>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x13,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_LookOnly>();
        });
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x14,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket>();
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

    // Java RenameItemC2SPacket: anvil name-field text. Local id 0x1E.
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

    // STATUS - SERVERBOUND / CLIENTBOUND (Minecraft 1.16.1)
    registry.registerPacket(NetworkState::STATUS, NetworkSide::SERVERBOUND, 0x00,
        []() { return std::make_unique<packet::c2s::status::QueryRequestC2SPacket>(); });
    registry.registerPacket(NetworkState::STATUS, NetworkSide::CLIENTBOUND, 0x00,
        []() { return std::make_unique<packet::s2c::status::QueryResponseS2CPacket>(); });
    registry.registerPacket(NetworkState::STATUS, NetworkSide::SERVERBOUND, 0x01,
        []() { return std::make_unique<packet::c2s::status::QueryPingC2SPacket>(); });
    registry.registerPacket(NetworkState::STATUS, NetworkSide::CLIENTBOUND, 0x01,
        []() { return std::make_unique<packet::s2c::status::QueryPongS2CPacket>(); });

    // Remote 1.16.1 Java connections do not use this private packet registry.
    // Java protocol framing is decoded/encoded by JavaClientTranslator using
    // the packet IDs in minecraftsource/net/minecraft/network/NetworkState.java.
    // Keep this registry for in-memory/private JavaStone packets only.

}

} // namespace network
