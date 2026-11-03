#include "server/IntegratedServer.h"
#include "server/command/LocateCommand.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "block/Blocks.h"
#include "util/math/BlockPos.h"

#include <algorithm>

using namespace ::network::packet::s2c::play;

namespace server {

IntegratedServer::IntegratedServer() {
    networkHandler_ = std::make_shared<network::ServerPlayNetworkHandler>(
        [this](const ::network::Packet& packet) {
            // Send packet to client via bridge
            // This will be set in connectToNetwork
        }
    );
}

void IntegratedServer::initialize(std::int64_t worldSeed,
                                   std::function<const ::world::gen::BiomeDefinition&(int, int)> biomeLookup) {
    worldSeed_ = worldSeed;
    biomeLookup_ = std::move(biomeLookup);
    serverWorld_ = std::make_unique<world::ServerWorld>(worldSeed);
    chunkManager_ = std::make_unique<world::ServerChunkManager>(serverWorld_.get());

    // Set up chunk data callback to send packets when ready
    chunkManager_->setChunkDataCallback([this](int chunkX, int chunkZ,
                                                 const std::vector<std::uint16_t>& blocks,
                                                 const std::vector<std::uint8_t>& biomes) {
        auto chunkPacket = std::make_shared<ChunkDataS2CPacket>();
        chunkPacket->chunkX = chunkX;
        chunkPacket->chunkZ = chunkZ;
        chunkPacket->blocks = blocks;
        chunkPacket->biomes = biomes;
        chunkPacket->isFullChunk = true;
        networkHandler_->sendPacket(chunkPacket);
    });
}

void IntegratedServer::connectToNetwork(::network::InMemoryNetworkBridge& bridge) {
    // Set up server's send callback to send to client
    networkHandler_ = std::make_shared<network::ServerPlayNetworkHandler>(
        [&bridge](const ::network::Packet& packet) {
            bridge.sendServerToClient(packet);
        }
    );
    configureHandlerCallbacks();

    // Set up bridge to route client packets to server (single shared dispatch)
    bridge.setClientToServerCallback([this](const ::network::Packet& packet) {
        networkHandler_->handlePacket(packet);
    });
}

void IntegratedServer::attachHandler(std::shared_ptr<::server::network::ServerPlayNetworkHandler> handler) {
    networkHandler_ = std::move(handler);
    configureHandlerCallbacks();
}

void IntegratedServer::configureHandlerCallbacks() {
    networkHandler_->setPlayerPositionCallback([this](double x, double z) {
        updatePlayerPosition(x, z);
    });
    networkHandler_->setChunkRequestCallback([this](double x, double z, int viewDistance) {
        requestChunksAroundPlayer(x, z, viewDistance);
    });
    networkHandler_->setPlayerActionCallback([this](const auto& packet) {
        handlePlayerAction(packet);
    });
    networkHandler_->setBlockInteractCallback([this](const auto& packet, int selectedSlot) {
        handleBlockInteract(packet, selectedSlot);
    });
    networkHandler_->setSelectedSlotCallback([this](int selectedSlot) {
        playerInventory_.setSelectedSlot(selectedSlot);
    });
}

void IntegratedServer::handlePlayerAction(
    const ::network::packet::c2s::play::PlayerActionC2SPacket& packet) {
    using Action = ::network::packet::c2s::play::PlayerActionC2SPacket::Action;
    if (!serverWorld_ || packet.action != Action::STOP_DESTROY_BLOCK ||
        serverWorld_->getBlock(packet.blockX, packet.blockY, packet.blockZ) == 0) return;
    if (serverWorld_->setBlock(packet.blockX, packet.blockY, packet.blockZ, 0)) {
        sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0);
    }
}

void IntegratedServer::handleBlockInteract(
    const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet,
    int selectedSlot) {
    if (!serverWorld_ || selectedSlot < 0 || selectedSlot >= inventory::PlayerInventory::HOTBAR_SIZE) return;
    playerInventory_.setSelectedSlot(selectedSlot);
    const inventory::ItemStack stack = playerInventory_.getMainHandStack();
    if (stack.isEmpty()) return;

    const Math::BlockPos target(packet.blockX, packet.blockY, packet.blockZ);
    const Math::BlockPos placePos = target.offset(static_cast<Math::Direction>(packet.face));
    if (serverWorld_->getBlock(placePos.getX(), placePos.getY(), placePos.getZ()) != 0) return;
    if (stack.item < 0 || stack.item >= static_cast<int>(block::Blocks::count())) return;
    if (!serverWorld_->setBlock(placePos.getX(), placePos.getY(), placePos.getZ(),
                                static_cast<std::uint16_t>(stack.item))) return;

    sendBlockUpdate(placePos.getX(), placePos.getY(), placePos.getZ(), stack.item);
    inventory::ItemStack remaining = stack;
    if (remaining.count > 1) {
        --remaining.count;
    } else {
        remaining = inventory::ItemStack();
    }
    playerInventory_.setStack(selectedSlot, remaining);
}

void IntegratedServer::sendBlockUpdate(int x, int y, int z, std::uint16_t blockState) {
    if (!networkHandler_) return;
    auto packet = std::make_shared<::network::packet::s2c::play::BlockUpdateS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->blockState = blockState;
    networkHandler_->sendPacket(packet);
}

void IntegratedServer::updatePlayerPosition(double x, double z) {
    prevPlayerX_ = playerX_;
    prevPlayerZ_ = playerZ_;
    playerX_ = x;
    playerZ_ = z;

    // Update command source
    server::command::CommandSource source;
    source.worldSeed = worldSeed_;
    source.x = static_cast<int>(x);
    source.z = static_cast<int>(z);
    source.biomeAt = biomeLookup_;
    networkHandler_->setCommandSource(source);
}

void IntegratedServer::requestChunksAroundPlayer(double x, double z, int viewDistance) {
    if (!chunkManager_) return;

    // Calculate player chunk position
    int playerChunkX = static_cast<int>(std::floor(x / 16.0));
    int playerChunkZ = static_cast<int>(std::floor(z / 16.0));

    // Calculate movement direction for chunk prioritization
    double moveDirX = playerX_ - prevPlayerX_;
    double moveDirZ = playerZ_ - prevPlayerZ_;
    const double moveLength = std::sqrt(moveDirX * moveDirX + moveDirZ * moveDirZ);
    if (moveLength > 0.01) {
        moveDirX /= moveLength;
        moveDirZ /= moveLength;
    } else {
        moveDirX = 0.0;
        moveDirZ = 0.0;
    }

    // Request chunks asynchronously via ServerChunkManager
    // This runs in background thread, preventing client lag
    chunkManager_->requestChunksAroundPlayer(playerChunkX, playerChunkZ, viewDistance, moveDirX, moveDirZ);
}

} // namespace server
