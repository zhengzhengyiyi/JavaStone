#include "server/IntegratedServer.h"
#include "server/command/LocateCommand.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "block/Blocks.h"
#include "util/math/BlockPos.h"
#include "world/WorldSaveHandler.h"

#include <algorithm>
#include <chrono>
#include <iostream>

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

IntegratedServer::~IntegratedServer() {
    chunkManager_.reset();
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        autosaveRunning_ = false;
    }
    autosaveCondition_.notify_all();
    if (autosaveThread_.joinable()) autosaveThread_.join();
    saveBasicData();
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
        std::vector<std::uint16_t> chunkBlocks = blocks;
        std::vector<std::uint8_t> chunkBiomes = biomes;
        if (saveHandler_) {
            ::network::WorldSnapshot savedChunk;
            savedChunk.originX = chunkX * 16;
            savedChunk.originZ = chunkZ * 16;
            savedChunk.minY = 0;
            savedChunk.width = 16;
            savedChunk.depth = 16;
            savedChunk.height = 256;
            savedChunk.blocks.assign(16u * 16u * 256u, 0);
            savedChunk.biomes.assign(16u * 16u, 0);
            savedChunk.loadedChunks = {1};
            if (saveHandler_->loadChunk(savedChunk, chunkX, chunkZ)) {
                chunkBlocks = savedChunk.blocks;
                chunkBiomes = savedChunk.biomes;
                serverWorld_->setChunkData(chunkX, chunkZ, chunkBlocks, chunkBiomes);
            }
        }
        for (const auto& spawn : entity::generatePassiveAnimalSpawns(worldSeed_, chunkX, chunkZ, chunkBlocks)) {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            if (animals_.find(spawn.entityId) == animals_.end()) {
                animals_.emplace(spawn.entityId, std::make_shared<entity::PassiveAnimalEntity>(
                    spawn.kind, spawn.entityId, spawn.x, spawn.y, spawn.z));
            }
        }
        auto chunkPacket = std::make_shared<ChunkDataS2CPacket>();
        chunkPacket->chunkX = chunkX;
        chunkPacket->chunkZ = chunkZ;
        chunkPacket->blocks = std::move(chunkBlocks);
        chunkPacket->biomes = std::move(chunkBiomes);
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

void IntegratedServer::configureAutosave(std::shared_ptr<::world::WorldSaveHandler> saveHandler,
                                          std::string playerUuid, std::string gameMode,
                                          std::string levelName, int spawnX, int spawnY, int spawnZ) {
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        saveHandler_ = std::move(saveHandler);
        savePlayerUuid_ = std::move(playerUuid);
        saveGameMode_ = std::move(gameMode);
        saveLevelName_ = std::move(levelName);
        saveSpawnX_ = spawnX;
        saveSpawnY_ = spawnY;
        saveSpawnZ_ = spawnZ;
        if (autosaveRunning_ || !saveHandler_) return;
        autosaveRunning_ = true;
    }
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = spawnX;
        playerY_ = spawnY;
        playerZ_ = spawnZ;
    }

    autosaveThread_ = std::thread([this]() {
        std::unique_lock<std::mutex> lock(autosaveMutex_);
        while (!autosaveCondition_.wait_for(lock, std::chrono::seconds(5), [this]() {
            return !autosaveRunning_;
        })) {
            lock.unlock();
            saveBasicData();
            lock.lock();
        }
    });
}

void IntegratedServer::configureHandlerCallbacks() {
    networkHandler_->setGameModeId(saveGameMode_ == "creative" ? 1 : saveGameMode_ == "adventure" ? 2 :
                                   saveGameMode_ == "spectator" ? 3 : 0);
    networkHandler_->setPlayerPositionCallback([this](double x, double y, double z) {
        updatePlayerPosition(x, y, z);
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
    networkHandler_->setEntityAttackCallback([this](int entityId, float damage, float knockbackX,
                                                    float knockbackZ, bool critical, bool strong,
                                                    bool sprintKnockback) {
        return handleAnimalAttack(entityId, damage, knockbackX, knockbackZ,
                                  critical, strong, sprintKnockback);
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
    const auto placeBlockId = inventory::blockIdForItem(stack.item);
    if (!placeBlockId) return;

    const Math::BlockPos target(packet.blockX, packet.blockY, packet.blockZ);
    const Math::BlockPos placePos = target.offset(static_cast<Math::Direction>(packet.face));
    if (serverWorld_->getBlock(placePos.getX(), placePos.getY(), placePos.getZ()) != 0) return;
    if (!serverWorld_->setBlock(placePos.getX(), placePos.getY(), placePos.getZ(),
                                *placeBlockId)) return;

    sendBlockUpdate(placePos.getX(), placePos.getY(), placePos.getZ(), *placeBlockId);
    inventory::ItemStack remaining = stack;
    if (remaining.count > 1) {
        --remaining.count;
    } else {
        remaining = inventory::ItemStack();
    }
    playerInventory_.setStack(selectedSlot, remaining);
}

bool IntegratedServer::handleAnimalAttack(int entityId, float damage, float knockbackX, float knockbackZ,
                                           bool critical, bool strong, bool sprintKnockback) {
    advanceAnimalsToNow();
    double playerX = 0.0;
    double playerY = 0.0;
    double playerZ = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX = playerX_;
        playerY = playerY_;
        playerZ = playerZ_;
    }
    ::network::packet::s2c::play::EntityDamageS2CPacket response;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || found->second->isDead()) return false;
        auto& animal = *found->second;
        const double dx = animal.getX() - playerX;
        const double dy = animal.getY() - playerY;
        const double dz = animal.getZ() - playerZ;
        if (dx * dx + dy * dy + dz * dz >= 36.0) return false;
        animal.damage(std::clamp(damage, 0.0f, 2.0f));
        const double knockbackStrength = std::hypot(knockbackX, knockbackZ);
        animal.applyKnockback(knockbackX, knockbackStrength, knockbackZ);
        response.entityId = entityId;
        response.health = animal.getHealth();
        response.dead = animal.isDead();
        response.x = animal.getX();
        response.y = animal.getY();
        response.z = animal.getZ();
        response.velocityX = animal.getVelocityX();
        response.velocityY = animal.getVelocityY();
        response.velocityZ = animal.getVelocityZ();
        response.critical = critical;
        response.strong = strong;
        response.sprintKnockback = sprintKnockback;
    }
    networkHandler_->sendPacket(std::make_shared<::network::packet::s2c::play::EntityDamageS2CPacket>(response));
    return true;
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

void IntegratedServer::updatePlayerPosition(double x, double y, double z) {
    advanceAnimalsToNow();
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        prevPlayerX_ = playerX_;
        prevPlayerZ_ = playerZ_;
        playerX_ = x;
        playerY_ = y;
        playerZ_ = z;
    }

    // Update command source
    server::command::CommandSource source;
    source.worldSeed = worldSeed_;
    source.x = static_cast<int>(x);
    source.z = static_cast<int>(z);
    source.biomeAt = biomeLookup_;
    networkHandler_->setCommandSource(source);
}

void IntegratedServer::saveBasicData() {
    if (!saveHandler_) return;
    bool success = true;
    if (serverWorld_) {
        const auto dirtySnapshots = serverWorld_->createDirtySnapshots();
        for (const auto& dirty : dirtySnapshots) {
            if (saveHandler_->saveChunks(dirty.snapshot)) {
                serverWorld_->acknowledgeSavedChunks(dirty.chunkVersions);
            } else {
                success = false;
            }
        }
    }

    ::world::SavedPlayerPosition player;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        player.x = playerX_;
        player.y = playerY_;
        player.z = playerZ_;
    }
    player.onGround = false;
    success = saveHandler_->saveWorld(worldSeed_, saveGameMode_, saveLevelName_,
        saveSpawnX_, saveSpawnY_, saveSpawnZ_) && success;
    if (!savePlayerUuid_.empty()) {
        success = saveHandler_->savePlayerData(savePlayerUuid_, player) && success;
    }
    if (!success) std::cerr << "IntegratedServer: autosave failed" << std::endl;
}

void IntegratedServer::advanceAnimalsToNow() {
    std::lock_guard<std::mutex> tickLock(animalTickMutex_);
    const auto now = std::chrono::steady_clock::now();
    if (lastAnimalTickTime_ == std::chrono::steady_clock::time_point{}) {
        lastAnimalTickTime_ = now;
        return;
    }

    constexpr auto tickPeriod = std::chrono::milliseconds(50);
    auto elapsed = now - lastAnimalTickTime_;
    lastAnimalTickTime_ = now;
    elapsed = std::min(elapsed, std::chrono::steady_clock::duration(std::chrono::seconds(1)));
    animalTickRemainder_ += elapsed;
    int ticks = 0;
    while (animalTickRemainder_ >= tickPeriod && ticks < 20) {
        animalTickRemainder_ -= tickPeriod;
        ++ticks;
    }
    if (ticks == 0) return;

    std::lock_guard<std::mutex> animalsLock(animalsMutex_);
    double playerX = 0.0;
    double playerZ = 0.0;
    {
        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
        playerX = playerX_;
        playerZ = playerZ_;
    }
    constexpr double activeEntityRadiusSquared = 128.0 * 128.0;
    for (auto animal = animals_.begin(); animal != animals_.end();) {
        const double dx = animal->second->getX() - playerX;
        const double dz = animal->second->getZ() - playerZ;
        if (animal->second->isDead() || dx * dx + dz * dz > activeEntityRadiusSquared) {
            animal = animals_.erase(animal);
        } else {
            ++animal;
        }
    }
    for (int tick = 0; tick < ticks; ++tick) {
        for (auto& [entityId, animal] : animals_) {
            (void)entityId;
            if (animal && !animal->isDead()) {
                animal->tickWithCollision([this](const Math::Box& box) {
                    return serverWorld_ && serverWorld_->collides(box);
                });
            }
        }
    }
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
