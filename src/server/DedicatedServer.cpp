#include "server/DedicatedServer.h"
#include "server/network/ServerPlayNetworkHandler.h"
#include "network/PacketRegistry.h"
#include "network/Packet.h"
#include "network/packet/HandshakeC2SPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "server/advancement/AdvancementManager.h"
#include "util/Logger.h"
#include "world/ChunkSerializer.h"
#include "world/WorldSaveHandler.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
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
    const auto bootStart = std::chrono::steady_clock::now();
    options_ = options;
    // Java DedicatedServer boot lines, in vanilla order.
    ::util::Logger::info("Server", "Starting minecraft server version 1.16.1");
    ::util::Logger::info("Server", "Loading properties");
    // Java prints the server.properties game type uppercased.
    std::string defaultGameType = options_.gameMode;
    std::transform(defaultGameType.begin(), defaultGameType.end(),
                   defaultGameType.begin(), ::toupper);
    ::util::Logger::info("Server", "Default game type: " + defaultGameType);
    saveHandler_ = std::make_shared<::world::WorldSaveHandler>(
        (std::filesystem::path("minecraft/saves") / options_.worldName).string(), nullptr, nullptr);
    ::world::SavedWorldMetadata savedMetadata;
    const bool hasWorldMetadata = saveHandler_->loadWorldMetadata(savedMetadata);
    if (hasWorldMetadata) {
        options_.seed = savedMetadata.seed;
        options_.gameMode = savedMetadata.gameMode;
        options_.spawnX = savedMetadata.spawnX;
        options_.spawnY = savedMetadata.spawnY;
        options_.spawnZ = savedMetadata.spawnZ;
    }

    // Block names must be registered before any chunk generation, exactly as
    // the client does, so ChunkSerializer can look blocks up by name.
    block::Blocks::initialize(assetRoot + "/minecraft/blockstates");
    // Loot tables and item ids are needed for block drops and chest loot.
    inventory::ItemRegistry::initialize(std::filesystem::path(assetRoot));
    ::world::LootTables::initialize(std::filesystem::path(assetRoot));
    ::world::RecipeManager::initialize(std::filesystem::path(assetRoot));
    server::advancement::AdvancementManager::initialize(
        std::filesystem::path(assetRoot));

    ::network::initializePacketRegistry();

    ::util::Logger::info("Server", "Preparing level \"" + options_.worldName + "\"");
    world_ = std::make_shared<IntegratedServer>();
    biomeLookup_ = [seed = options_.seed](int worldX, int worldZ) -> const ::world::gen::BiomeDefinition& {
        const std::vector<std::uint8_t> biome =
            ::world::ChunkSerializer::generateBiomeMap(seed, worldX, worldZ, 1, 1);
        return ::world::gen::BiomeRegistry::fromRawId(biome.front());
    };
    // Java LevelProperties: generator settings stored in level.dat drive
    // chunk generation (flat/buffet/...) for dedicated worlds too.
    {
        ::world::WorldGenSettings genSettings;
        genSettings.type = savedMetadata.generatorType;
        genSettings.structures = savedMetadata.structures;
        genSettings.bonusChest = savedMetadata.bonusChest;
        genSettings.flat = savedMetadata.flatOptions;
        genSettings.buffet = savedMetadata.buffetOptions;
        ::world::setActiveWorldGenSettings(genSettings);
    }
    const auto levelPrepStart = std::chrono::steady_clock::now();
    world_->initialize(options_.seed, biomeLookup_);
    world_->configureAutosave(saveHandler_, {}, options_.gameMode, options_.worldName,
        static_cast<int>(std::floor(options_.spawnX)), static_cast<int>(std::floor(options_.spawnY)),
        static_cast<int>(std::floor(options_.spawnZ)),
        hasWorldMetadata ? savedMetadata.difficulty : 2,
        hasWorldMetadata ? &savedMetadata : nullptr);
    ::util::Logger::info("Server", "Preparing start region for dimension minecraft:overworld");
    ::util::Logger::info("Server", "Time elapsed: " +
        std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - levelPrepStart).count()) + " ms");

    serverConnection_ = std::make_unique<::network::ServerConnection>();
    ::util::Logger::info("Server", "Starting Minecraft server on *:" +
        std::to_string(options_.port));
    const int boundPort = serverConnection_->start(
        options_.port,
        [this](std::shared_ptr<::network::RemoteClientConnection> remote) {
            onClientConnected(std::move(remote));
        });

    if (boundPort < 0) {
        ::util::Logger::error("Server", "DedicatedServer: failed to start on port " + std::to_string(options_.port));
        return false;
    }

    options_.port = boundPort;
    const double bootSeconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - bootStart).count();
    char doneBuf[64];
    std::snprintf(doneBuf, sizeof(doneBuf), "Done (%.3fs)! For help, type \"help\"", bootSeconds);
    ::util::Logger::info("Server", doneBuf);
    ::util::Logger::info("Server", "DedicatedServer: started. World '" + options_.worldName
              + "' seed=" + std::to_string(options_.seed) + " on port " + std::to_string(boundPort)
              + ". Connect with Direct Connect to this host.");
    running_ = true;
    return true;
}

void DedicatedServer::onClientConnected(std::shared_ptr<::network::RemoteClientConnection> remote) {
    // The integrated-server world model drives a single player; keep only one
    // active session. Replace any previous session.
    std::shared_ptr<ClientSession> session = std::make_shared<ClientSession>();
    session->remote = remote;

    // Outgoing: serialize every server->client packet over this client's socket.
    // Chat packets are also echoed to the server console.
    session->handler = std::make_shared<network::ServerPlayNetworkHandler>(
        [remote](const ::network::Packet& packet) {
            if (auto chat = dynamic_cast<const ::network::packet::s2c::play::ChatMessageS2CPacket*>(&packet)) {
                ::util::Logger::info("Chat", chat->message);
            }
            remote->send(packet);
        });

    // Wire the world's chunk generation + position tracking to this handler.
    world_->attachHandler(session->handler);

    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        activeSession_ = session;
    }

    std::weak_ptr<ClientSession> weakSession = session;
    remote->setDisconnectCallback([this, weakSession]() {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        if (auto s = weakSession.lock()) {
            if (activeSession_ == s) {
                if (!s->playerName.empty())
                    ::util::Logger::info("Server", s->playerName + " left the game");
                activeSession_.reset();
            }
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

                // Resolve the player identity the same way the client does and
                // restore their saved position so they rejoin where they left
                // off instead of the world spawn.
                const std::string playerUuid =
                    ::world::resolvePlayerUuid(session->playerName);
                ::world::SavedPlayerPosition savedPosition;
                double spawnX = options_.spawnX;
                double spawnY = options_.spawnY;
                double spawnZ = options_.spawnZ;
                float spawnYaw = 0.0f;
                float spawnPitch = 0.0f;
                bool spawnOnGround = false;
                if (saveHandler_ && saveHandler_->loadPlayerData(playerUuid, savedPosition)) {
                    spawnX = savedPosition.x;
                    spawnY = savedPosition.y;
                    spawnZ = savedPosition.z;
                    spawnYaw = savedPosition.yaw;
                    spawnPitch = savedPosition.pitch;
                    spawnOnGround = savedPosition.onGround;
                }
                world_->setSavedPlayer(playerUuid, spawnX, spawnY, spawnZ,
                                       spawnYaw, spawnPitch, spawnOnGround,
                                       ::world::dimensionFromNbtId(savedPosition.dimension));
                if (!savedPosition.inventory.empty()) {
                    world_->loadSavedInventory(savedPosition);
                }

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
                join.dimensionType = ::world::dimensionName(
                    ::world::dimensionFromNbtId(savedPosition.dimension));
                join.maxPlayers = 20;
                join.levelType = "default";
                join.viewDistance = options_.viewDistance;
                join.reducedDebugInfo = false;
                join.enableRespawnScreen = true;
                join.spawnX = spawnX;
                join.spawnY = spawnY;
                join.spawnZ = spawnZ;
                join.spawnYaw = spawnYaw;
                join.spawnPitch = spawnPitch;
                join.levelName = options_.worldName;
                session->remote->send(join);

                ::util::Logger::info("Server", hello->playerName + " joined the game");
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
    // Java DedicatedServer.shutdown order.
    ::util::Logger::info("Server", "Stopping server");
    if (serverConnection_) serverConnection_->stop();
    {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        activeSession_.reset();
    }
    ::util::Logger::info("Server", "Saving players");
    ::util::Logger::info("Server", "Saving worlds");
    world_.reset();
    serverConnection_.reset();
    // Java SessionLock.close(): release the world lock after the final save.
    if (saveHandler_) saveHandler_->releaseSessionLock();
    ::util::Logger::info("Server", "All dimensions are saved");
    runCondition_.notify_all();
    ::util::Logger::info("Server", "DedicatedServer: stopped");
}

} // namespace server
