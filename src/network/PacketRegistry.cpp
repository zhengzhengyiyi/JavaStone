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

// Additional packets for multiplayer (following Java structure)
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/KeepAliveC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"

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
    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x26,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::GameJoinS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x22,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ChunkDataS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0F,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ChatMessageS2CPacket>();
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

    // NOTE: EntityPositionS2CPacket previously reused id 0x26, which collided
    // with GameJoinS2CPacket and would have made GameJoin decode as the wrong
    // type over a real socket. It is intentionally not registered here; it is
    // unused by the play flow.

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x41,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::HealthUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x21,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::KeepAliveS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x0B,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::BlockUpdateS2CPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::CLIENTBOUND, 0x17,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        });

    // PLAY state - SERVERBOUND
    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x03,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::ChatMessageC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x10,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::KeepAliveC2SPacket>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x2C,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerInteractBlockC2CPacket>();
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

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x15,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_PositionOnly>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x16,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_LookOnly>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x17,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::PlayerMoveC2SPacket_Both>();
        });

    registry.registerPacket(NetworkState::PLAY, NetworkSide::SERVERBOUND, 0x18,
        []() -> std::unique_ptr<Packet> {
            return std::make_unique<packet::c2s::play::RequestChunksC2SPacket>();
        });
}

} // namespace network
