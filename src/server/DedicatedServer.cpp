#include "server/DedicatedServer.h"
#include "server/network/ServerPlayNetworkHandler.h"
#include "network/PacketRegistry.h"
#include "network/Packet.h"
#include "network/packet/HandshakeC2SPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "block/Blocks.h"
#include "world/ChunkSerializer.h"
#include "world/WorldSaveHandler.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <iostream>

namespace server {

namespace {

int gameModeToInt(const std::string& mode) {
    if (mode == "creative") return 1;
    if (mode == "adventure") return 2;
    if (mode == "spectator") return 3;
    return 0; // survival
}

} // namespace

struct DedicatedServer::ClientSession {
    std::shared_ptr<::network::RemoteClientConnection> remote;
    std::shared_ptr<network::ServerPlayNetworkHandler> handler;
    std::string playerName;
};

DedicatedServer::DedicatedServer() = default;

DedicatedServer::~DedicatedServer() {
    stop();
}

bool DedicatedServer::start(const Options& options, const std::string& assetRoot) {
    options_ = options;
    auto saveHandler = std::make_shared<::world::WorldSaveHandler>(
        (std::filesystem::path("minecraft/saves") / options_.worldName).string(), nullptr, nullptr);
    ::world::SavedWorldMetadata savedMetadata;
    if (saveHandler->loadWorldMetadata(savedMetadata)) {
        options_.seed = savedMetadata.seed;
        options_.gameMode = savedMetadata.gameMode;
        options_.spawnX = savedMetadata.spawnX;
        options_.spawnY = savedMetadata.spawnY;
        options_.spawnZ = savedMetadata.spawnZ;
    }

    // Block names must be registered before any chunk generation, exactly as
    // the client does, so ChunkSerializer can look blocks up by name.
    block::Blocks::initialize(assetRoot + "/minecraft/blockstates");

    ::network::initializePacketRegistry();

    world_ = std::make_shared<IntegratedServer>();
    biomeLookup_ = [seed = options_.seed](int worldX, int worldZ) -> const ::world::gen::BiomeDefinition& {
        const std::vector<std::uint8_t> biome =
            ::world::ChunkSerializer::generateBiomeMap(seed, worldX, worldZ, 1, 1);
        return ::world::gen::BiomeRegistry::fromRawId(biome.front());
    };
    world_->initialize(options_.seed, biomeLookup_);
    world_->configureAutosave(std::move(saveHandler), {}, options_.gameMode, options_.worldName,
        static_cast<int>(std::floor(options_.spawnX)), static_cast<int>(std::floor(options_.spawnY)),
        static_cast<int>(std::floor(options_.spawnZ)));

    serverConnection_ = std::make_unique<::network::ServerConnection>();
    const int boundPort = serverConnection_->start(
        options_.port,
        [this](std::shared_ptr<::network::RemoteClientConnection> remote) {
            onClientConnected(std::move(remote));
        });

    if (boundPort < 0) {
        std::cerr << "DedicatedServer: failed to start on port " << options_.port << std::endl;
        return false;
    }

    options_.port = boundPort;
    std::cout << "DedicatedServer: started. World '" << options_.worldName
              << "' seed=" << options_.seed << " on port " << boundPort
              << ". Connect with Direct Connect to this host." << std::endl;
    running_ = true;
    return true;
}

void DedicatedServer::onClientConnected(std::shared_ptr<::network::RemoteClientConnection> remote) {
    // The integrated-server world model drives a single player; keep only one
    // active session. Replace any previous session.
    std::shared_ptr<ClientSession> session = std::make_shared<ClientSession>();
    session->remote = remote;

    // Outgoing: serialize every server->client packet over this client's socket.
    session->handler = std::make_shared<network::ServerPlayNetworkHandler>(
        [remote](const ::network::Packet& packet) { remote->send(packet); });

    // Wire the world's chunk generation + position tracking to this handler.
    world_->attachHandler(session->handler);

    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        activeSession_ = session;
    }

    std::weak_ptr<ClientSession> weakSession = session;
    remote->setDisconnectCallback([this, weakSession]() {
        std::cout << "DedicatedServer: client disconnected" << std::endl;
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        if (auto s = weakSession.lock()) {
            if (activeSession_ == s) activeSession_.reset();
        }
    });

    // Incoming: drive the handshake -> login -> play state machine, then hand
    // play packets to the play handler.
    auto world = world_;
    remote->setPacketHandler([session, world, this](std::unique_ptr<::network::Packet> packet) {
        if (!packet) return;
        auto& conn = session->remote->getNetworkConnection();
        const ::network::NetworkState state = conn.getState();

        if (state == ::network::NetworkState::HANDSHAKING) {
            if (auto handshake = dynamic_cast<::network::packet::c2s::handshake::HandshakeC2SPacket*>(packet.get())) {
                conn.setState(::network::NetworkState::LOGIN);
                return;
            }
            return; // unexpected packet
        }

        if (state == ::network::NetworkState::LOGIN) {
            if (auto hello = dynamic_cast<::network::packet::c2s::login::LoginHelloC2SPacket*>(packet.get())) {
                session->playerName = hello->playerName;
                session->handler->setPlayerName(session->playerName);

                // Accept the login and switch the client to PLAY.
                ::network::packet::s2c::login::LoginSuccessS2CPacket loginSuccess;
                loginSuccess.playerId = "server-player";
                loginSuccess.playerName = hello->playerName;
                session->remote->send(loginSuccess);
                conn.setState(::network::NetworkState::PLAY);

                // Send the join packet so the client can enter the world.
                ::network::packet::s2c::play::GameJoinS2CPacket join;
                join.entityId = 1;
                join.gameMode = gameModeToInt(options_.gameMode);
                join.worldSeed = options_.seed;
                join.dimensionType = "minecraft:overworld";
                join.maxPlayers = 20;
                join.levelType = "default";
                join.viewDistance = options_.viewDistance;
                join.reducedDebugInfo = false;
                join.enableRespawnScreen = true;
                join.spawnX = options_.spawnX;
                join.spawnY = options_.spawnY;
                join.spawnZ = options_.spawnZ;
                join.levelName = options_.worldName;
                session->remote->send(join);

                std::cout << "DedicatedServer: player '" << hello->playerName << "' joined" << std::endl;
                return;
            }
            return;
        }

        // PLAY: route to the play handler (chat/commands, movement, chunk
        // requests, keep-alive).
        session->handler->handlePacket(*packet);
    });
}

void DedicatedServer::run() {
    std::unique_lock<std::mutex> lock(runMutex_);
    runCondition_.wait(lock, [this] { return !running_; });
}

void DedicatedServer::stop() {
    if (!running_.exchange(false)) return;
    if (serverConnection_) serverConnection_->stop();
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        activeSession_.reset();
    }
    world_.reset();
    serverConnection_.reset();
    runCondition_.notify_all();
    std::cout << "DedicatedServer: stopped" << std::endl;
}

} // namespace server
