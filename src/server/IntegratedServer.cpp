#include "server/IntegratedServer.h"
#include "server/command/LocateCommand.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"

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

    // Set up bridge to route client packets to server
    bridge.setClientToServerCallback([this](const ::network::Packet& packet) {
        // Process packet based on type
        if (auto chatPacket = dynamic_cast<const ::network::packet::c2s::play::ChatMessageC2SPacket*>(&packet)) {
            networkHandler_->onChatMessage(*chatPacket);
        } else if (auto movePacket = dynamic_cast<const ::network::packet::c2s::play::PlayerMoveC2SPacket*>(&packet)) {
            networkHandler_->onPlayerMove(*movePacket);
        }
    });
}

void IntegratedServer::updatePlayerPosition(double x, double z) {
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

    // Request chunks asynchronously via ServerChunkManager
    // This runs in background thread, preventing client lag
    chunkManager_->requestChunksAroundPlayer(playerChunkX, playerChunkZ, viewDistance);
}

} // namespace server
