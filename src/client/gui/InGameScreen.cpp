#include "client/gui/InGameScreen.h"
#include "server/command/LocateCommand.h"
#include "client/gui/GameMenuScreen.h"
#include "client/gui/SettingsScreen.h"
#include "client/gui/ChatScreen.h"
#include "client/gui/hud/InGameHud.h"
#include "client/IntegratedClient.h"
#include "block/Blocks.h"
#include "render/Window.h"
#include "world/ChunkDistance.h"
#include "world/WorldSaveHandler.h"
#include "world/structure/StructureContext.h"
#include "world/structure/StructureManager.h"
#include "world/structure/VillageGenerator.h"
#include "world/gen/BiomeRegistry.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/ClientCommandC2SPacket.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <set>
#include <sstream>
#include <string>

namespace Client::Gui {
namespace {

const char* animalName(entity::PassiveAnimalKind kind) {
    switch (kind) {
    case entity::PassiveAnimalKind::COW: return "cow";
    case entity::PassiveAnimalKind::SHEEP: return "sheep";
    case entity::PassiveAnimalKind::PIG: return "pig";
    }
    return "animal";
}

} // namespace

InGameScreen::InGameScreen(Render::Window& window,
                           std::shared_ptr<Render::GameRenderer> gameRenderer,
                           std::shared_ptr<client::IntegratedClient> integratedClient,
                           std::shared_ptr<network::WorldSnapshot> snapshot,
                           std::shared_ptr<world::WorldSaveHandler> saveHandler,
                           GameOptions& gameOptions,
                           int clientViewDistance,
                           double spawnX, double spawnY, double spawnZ,
                           float spawnYaw, float spawnPitch, std::string playerUuid,
                           std::string gameMode, std::string levelName,
                           std::int64_t worldSeed,
                           double mouseSensitivity, bool invertYMouse,
                           ReturnToTitleCallback returnToTitle,
                           OpenScreenCallback openScreen)
    : Screen("in_game")
    , window_(window)
    , gameRenderer_(std::move(gameRenderer))
    , integratedClient_(std::move(integratedClient))
    , snapshot_(std::move(snapshot))
    , clientWorld_(std::make_unique<client::ClientWorld>(snapshot_))
    , saveHandler_(std::move(saveHandler))
    , gameOptions_(gameOptions)
    , playerUuid_(std::move(playerUuid))
    , gameMode_(std::move(gameMode))
    , levelName_(std::move(levelName))
    , spawnX_(static_cast<int>(std::floor(spawnX)))
    , spawnY_(static_cast<int>(std::floor(spawnY)))
    , spawnZ_(static_cast<int>(std::floor(spawnZ)))
    , worldSeed_(worldSeed)
    , clientViewDistance_(world::ChunkDistance::clampClientViewDistance(clientViewDistance))
    , mouseSensitivity_(mouseSensitivity)
    , invertYMouse_(invertYMouse)
    , returnToTitle_(std::move(returnToTitle))
    , openScreen_(std::move(openScreen))
{
    // Initialize player inventory
    playerInventory_ = std::make_shared<inventory::PlayerInventory>();
    
    // Initialize HUD
    inGameHud_ = std::make_unique<Client::Gui::Hud::InGameHud>(playerInventory_);

    player_.setPosition(spawnX, spawnY, spawnZ, spawnYaw, spawnPitch);
    player_.setGameMode(gameMode_ == "creative" ? 1 : gameMode_ == "adventure" ? 2 :
                        gameMode_ == "spectator" ? 3 : 0);
    player_.initializeMovementTracking();
    const auto chunkLoadQueue = chunkLoadQueue_;
    const auto chatMessageQueue = chatMessageQueue_;
    integratedClient_->setPlayerPositionCallback([chunkLoadQueue](double x, double y, double z, float yaw, float pitch) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->playerPosition = ChunkLoadQueue::PlayerPositionUpdate{x, y, z, yaw, pitch};
    });

    // Set up chat message callback
    integratedClient_->setChatMessageCallback([chatMessageQueue](const std::string& message) {
        std::lock_guard<std::mutex> lock(chatMessageQueue->mutex);
        chatMessageQueue->messages.push_back(message);
        while (chatMessageQueue->messages.size() > 10) {
            chatMessageQueue->messages.pop_front();
        }
    });

    // Set up chunk data callback - receive chunks from server
    integratedClient_->setChunkDataCallback([chunkLoadQueue](int chunkX, int chunkZ,
                                                             const std::vector<std::uint16_t>& blocks,
                                                             const std::vector<std::uint8_t>& biomes) {
        LoadedChunk chunk;
        chunk.chunkX = chunkX;
        chunk.chunkZ = chunkZ;
        chunk.blocks = blocks;
        chunk.biomes = biomes;

        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->chunks.push_back(std::move(chunk));
    });
    integratedClient_->getNetworkHandler()->setBlockUpdateCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->blockUpdates.push_back({packet.blockX, packet.blockY, packet.blockZ,
                                                 static_cast<std::uint16_t>(packet.blockState)});
    });
    integratedClient_->getNetworkHandler()->setGameModeCallback([chunkLoadQueue](int gameModeId) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->gameModeId = gameModeId;
    });
    integratedClient_->getNetworkHandler()->setEntityDamageCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityDamageUpdates.push_back({packet.entityId, packet.health, packet.dead,
            packet.x, packet.y, packet.z, packet.velocityX, packet.velocityY, packet.velocityZ,
            packet.critical, packet.strong, packet.sprintKnockback});
    });

    if (snapshot_) {
        snapshot_->revision = nextRevision_++;
        snapshotCentreX_ = snapshot_->originX + snapshot_->width / 2;
        snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth / 2;
        viewDistanceChanged_ = true;
    }
    spawnPassiveAnimals();

}

void InGameScreen::init(int width, int height) {
    Screen::init(width, height);
    window_.setCursorLocked(true);
    std::cout << "InGameScreen: entered world (seed=" << worldSeed_ << ")" << std::endl;
}

void InGameScreen::removed() {
    window_.setCursorLocked(false);
    if (saveHandler_) {
        if (snapshot_) saveHandler_->saveChunks(*snapshot_);
        world::SavedPlayerPosition position;
        position.x = player_.getX();
        position.y = player_.getY();
        position.z = player_.getZ();
        position.yaw = player_.getYaw();
        position.pitch = player_.getPitch();
        position.onGround = player_.isOnGround();
        saveHandler_->savePlayerData(playerUuid_, position);
        saveHandler_->saveWorld(worldSeed_, gameMode_, levelName_, spawnX_, spawnY_, spawnZ_,
                    playerUuid_, &position);
    }
}

void InGameScreen::setClientViewDistance(int distance) {
    const int clampedDistance = world::ChunkDistance::clampClientViewDistance(distance);
    if (clientViewDistance_ == clampedDistance) return;
    clientViewDistance_ = clampedDistance;
    viewDistanceChanged_ = true;
}

void InGameScreen::tick() {
    applyPlayerPositionUpdate();
    applyGameModeUpdate();
    double mouseDeltaX = 0.0;
    double mouseDeltaY = 0.0;
    window_.getMouseDelta(mouseDeltaX, mouseDeltaY);
    player_.look(mouseDeltaX, mouseDeltaY, mouseSensitivity_, invertYMouse_);
    player_.setInput(window_.isKeyDown(GLFW_KEY_W), window_.isKeyDown(GLFW_KEY_S),
                     window_.isKeyDown(GLFW_KEY_A), window_.isKeyDown(GLFW_KEY_D),
                     window_.isKeyDown(GLFW_KEY_SPACE), window_.isKeyDown(GLFW_KEY_LEFT_SHIFT),
                     window_.isKeyDown(GLFW_KEY_LEFT_CONTROL));
    if (player_.isSprinting() != lastSprintCommand_) {
        auto packet = std::make_shared<network::packet::c2s::play::ClientCommandC2SPacket>();
        packet->mode = player_.isSprinting()
            ? network::packet::c2s::play::ClientCommandC2SPacket::Mode::START_SPRINTING
            : network::packet::c2s::play::ClientCommandC2SPacket::Mode::STOP_SPRINTING;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
        lastSprintCommand_ = player_.isSprinting();
    }
    if (player_.isSneaking() != lastSneakCommand_) {
        auto packet = std::make_shared<network::packet::c2s::play::ClientCommandC2SPacket>();
        packet->mode = player_.isSneaking()
            ? network::packet::c2s::play::ClientCommandC2SPacket::Mode::START_SNEAKING
            : network::packet::c2s::play::ClientCommandC2SPacket::Mode::STOP_SNEAKING;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
        lastSneakCommand_ = player_.isSneaking();
    }
    player_.tickMovement(*clientWorld_);
    for (const auto& animal : passiveAnimals_) {
        if (animal && !animal->isDead()) {
            animal->tickWithCollision([this](const Math::Box& box) {
                return !clientWorld_->doesNotCollide(box);
            });
        }
    }
    passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
        [](const auto& animal) { return !animal || animal->isDead(); }), passiveAnimals_.end());
    player_.sendMovementPackets(*integratedClient_);
    applyBlockUpdates();
    applyEntityDamageUpdates();
    applyChatMessages();

    if (miningHeld_ && miningPosition_) {
        const auto hit = raycastBlock(3.0);
        const bool sameTarget = hit && hit->pos.getX() == miningPosition_->getX() &&
            hit->pos.getY() == miningPosition_->getY() && hit->pos.getZ() == miningPosition_->getZ();
        if (!sameTarget) {
            sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::ABORT_DESTROY_BLOCK,
                            *miningPosition_, miningSide_);
            miningPosition_.reset();
            miningProgress_ = 0.0;
        } else {
            const int localX = miningPosition_->getX() - snapshot_->originX;
            const int localZ = miningPosition_->getZ() - snapshot_->originZ;
            const std::uint16_t blockId = snapshot_->getBlock(localX, miningPosition_->getY(), localZ);
            const float hardness = block::Blocks::getHardness(static_cast<block::BlockId>(blockId));
            const block::BlockDefinition& definition =
                block::Blocks::fromRawId(blockId);
            const inventory::ItemStack heldItem = playerInventory_->getMainHandStack();
            const bool hasPickaxe = heldItem.item == 4;
            const bool harvestable = definition.naturalStone ? hasPickaxe : true;
            const double toolSpeed = definition.naturalStone && hasPickaxe ? 8.0 : 1.0;
            if (hardness < 0.0f) {
                miningProgress_ = 0.0;
            } else if (hardness == 0.0f) {
                sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
                                *miningPosition_, miningSide_);
                miningPosition_.reset();
                miningProgress_ = 0.0;
            } else {
                const double hardnessTicks = static_cast<double>(hardness) * (harvestable ? 30.0 : 100.0);
                miningProgress_ += toolSpeed / hardnessTicks;
                if (miningProgress_ >= 1.0) {
                    sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
                                    *miningPosition_, miningSide_);
                    miningPosition_.reset();
                    miningProgress_ = 0.0;
                }
            }
        }
    }

    // Tick HUD
    if (inGameHud_) {
        inGameHud_->tick();
    }

    if (viewDistanceChanged_) {
        pendingSnapshotViewDistance_ = clientViewDistance_;
        maybeRechunk();
        viewDistanceChanged_ = false;
    }

    maybeRechunk();
}

void InGameScreen::maybeRechunk() {
    if (pendingSnapshot_.valid() &&
        pendingSnapshot_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        if (!pendingSnapshot_.get()) {
            std::cerr << "Chunk loading failed" << std::endl;
            viewDistanceChanged_ = true;
        } else if (pendingSnapshotViewDistance_ != clientViewDistance_) {
            viewDistanceChanged_ = true;
        }
    }

    if (initialMeshSubmitted_ && !expandedSnapshotPrepared_ &&
        (!gameRenderer_ || !gameRenderer_->isMeshPending())) {
        const int radius = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
        const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
        const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
        prepareSnapshot(centerChunkX, centerChunkZ, radius);
        expandedSnapshotPrepared_ = true;
        viewDistanceChanged_ = true;
    }

    if (expandedSnapshotPrepared_ && (!gameRenderer_ || !gameRenderer_->isMeshPending())) {
        applyLoadedChunks();
        unloadChunksOutsideViewDistance();
    }
    if (pendingSnapshot_.valid() || !expandedSnapshotPrepared_) return;

    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        if (!chunkLoadQueue_->chunks.empty()) return;
    }

    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    const int dx = centerChunkX - pendingCenterChunkX_;
    const int dz = centerChunkZ - pendingCenterChunkZ_;
    const int recenterThreshold = std::max(1, watchDistance / 2);
    const bool shouldRecenter = std::abs(dx) >= recenterThreshold || std::abs(dz) >= recenterThreshold;
    const bool dimensionsChanged = snapshot_->width != (watchDistance * 2 + 1) * 16;
    if (!viewDistanceChanged_ && !shouldRecenter && !dimensionsChanged) return;
    if (gameRenderer_ && gameRenderer_->isMeshPending()) return;

    prepareSnapshot(centerChunkX, centerChunkZ, watchDistance);
    // Request chunks from server instead of generating locally (async)
    integratedClient_->requestChunksAroundPlayer(player_.getX(), player_.getZ(), watchDistance);
}

void InGameScreen::prepareSnapshot(int centerChunkX, int centerChunkZ, int radius) {
    auto expanded = std::make_shared<network::WorldSnapshot>();
    expanded->originX = (centerChunkX - radius) * 16;
    expanded->originZ = (centerChunkZ - radius) * 16;
    expanded->minY = 0;
    expanded->width = (radius * 2 + 1) * 16;
    expanded->depth = (radius * 2 + 1) * 16;
    expanded->height = 256;
    expanded->blocks.resize(static_cast<std::size_t>(expanded->width) * expanded->depth * expanded->height);
    expanded->biomes.resize(static_cast<std::size_t>(expanded->width) * expanded->depth);
    expanded->loadedChunks.assign(static_cast<std::size_t>(expanded->width / 16) * (expanded->depth / 16), 0);

    if (snapshot_ && !snapshot_->loadedChunks.empty()) {
        for (int oldChunkZ = 0; oldChunkZ < snapshot_->depth / 16; ++oldChunkZ) {
            for (int oldChunkX = 0; oldChunkX < snapshot_->width / 16; ++oldChunkX) {
                const std::size_t oldChunkIndex = static_cast<std::size_t>(oldChunkZ) * (snapshot_->width / 16) + oldChunkX;
                if (!snapshot_->loadedChunks[oldChunkIndex]) continue;
                const int worldChunkX = snapshot_->originX / 16 + oldChunkX;
                const int worldChunkZ = snapshot_->originZ / 16 + oldChunkZ;
                const int distanceX = worldChunkX - centerChunkX;
                const int distanceZ = worldChunkZ - centerChunkZ;
                if (!world::ChunkDistance::isWithinCircularViewDistance(distanceX, distanceZ, radius)) continue;
                const int newChunkX = worldChunkX - expanded->originX / 16;
                const int newChunkZ = worldChunkZ - expanded->originZ / 16;
                if (newChunkX < 0 || newChunkX >= expanded->width / 16 ||
                    newChunkZ < 0 || newChunkZ >= expanded->depth / 16) continue;
                const std::size_t newChunkIndex = static_cast<std::size_t>(newChunkZ) *
                    (expanded->width / 16) + newChunkX;
                expanded->loadedChunks[newChunkIndex] = 1;
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            expanded->blocks[(static_cast<std::size_t>(y) * expanded->depth + newChunkZ * 16 + z) *
                                                 expanded->width + newChunkX * 16 + x] =
                                snapshot_->getBlock(oldChunkX * 16 + x, y, oldChunkZ * 16 + z);
                        }
                    }
                }
                for (int z = 0; z < 16; ++z) {
                    for (int x = 0; x < 16; ++x) {
                        expanded->biomes[static_cast<std::size_t>(newChunkZ * 16 + z) * expanded->width +
                                         newChunkX * 16 + x] = snapshot_->biomes[
                            static_cast<std::size_t>(oldChunkZ * 16 + z) * snapshot_->width + oldChunkX * 16 + x];
                    }
                }
            }
        }
    }
    expanded->revision = nextRevision_++;
    snapshot_ = std::move(expanded);
    clientWorld_->setSnapshot(snapshot_);
    snapshotCentreX_ = centerChunkX * 16;
    snapshotCentreZ_ = centerChunkZ * 16;
    pendingCenterChunkX_ = centerChunkX;
    pendingCenterChunkZ_ = centerChunkZ;
}

void InGameScreen::startChunkLoad(int centerChunkX, int centerChunkZ, int radius) {
    // Chunks are now sent from server via network packets
    // This old client-side generation is no longer used
    // pendingSnapshot_ = std::async(std::launch::async, ...);
    pendingSnapshot_ = std::async(std::launch::async, []() { return true; });
}

void InGameScreen::applyLoadedChunks() {
    bool changed = false;
    for (int count = 0; count < 1; ++count) {
        LoadedChunk chunk;
        {
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            if (chunkLoadQueue_->chunks.empty()) break;
            chunk = std::move(chunkLoadQueue_->chunks.front());
            chunkLoadQueue_->chunks.pop_front();
        }
        const int localX = chunk.chunkX * 16 - snapshot_->originX;
        const int localZ = chunk.chunkZ * 16 - snapshot_->originZ;
        if (localX < 0 || localZ < 0 || localX + 16 > snapshot_->width || localZ + 16 > snapshot_->depth ||
            chunk.blocks.size() != 16 * 16 * 256) continue;
        if (saveHandler_ && saveHandler_->loadChunk(*snapshot_, chunk.chunkX, chunk.chunkZ)) {
            for (int y = 0; y < 256; ++y) {
                for (int z = 0; z < 16; ++z) {
                    for (int x = 0; x < 16; ++x) {
                        chunk.blocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x] =
                            snapshot_->getBlock(localX + x, y, localZ + z);
                    }
                }
            }
            if (!snapshot_->biomes.empty()) {
                for (int z = 0; z < 16; ++z) {
                    std::copy_n(snapshot_->biomes.begin() + static_cast<std::size_t>(localZ + z) * snapshot_->width + localX,
                                16, chunk.biomes.begin() + z * 16);
                }
            }
        }
        for (int y = 0; y < 256; ++y) {
            for (int z = 0; z < 16; ++z) {
                const std::size_t destination =
                    (static_cast<std::size_t>(y) * snapshot_->depth + localZ + z) * snapshot_->width + localX;
                const std::size_t source = (static_cast<std::size_t>(y) * 16 + z) * 16;
                std::copy_n(chunk.blocks.begin() + source, 16, snapshot_->blocks.begin() + destination);
            }
        }
        if (chunk.biomes.size() == 256) {
            for (int z = 0; z < 16; ++z) {
                std::copy_n(chunk.biomes.begin() + z * 16, 16,
                            snapshot_->biomes.begin() + static_cast<std::size_t>(localZ + z) * snapshot_->width + localX);
            }
        }
        spawnPassiveAnimalsForChunk(chunk.chunkX, chunk.chunkZ, chunk.blocks);
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * (snapshot_->width / 16) + localX / 16;
        snapshot_->loadedChunks[chunkIndex] = 1;
        markChunkAndAdjacentChunksDirty(chunk.chunkX, chunk.chunkZ);
        changed = true;
    }
    if (changed) {
        spawnPassiveAnimals();
        const std::vector<int> noHeightmap;
        world::structure::StructureContext context{
            snapshot_->blocks, noHeightmap, noHeightmap,
            snapshot_->originX, snapshot_->originZ, snapshot_->width, snapshot_->depth,
            snapshot_->minY, snapshot_->height, worldSeed_,
            [this](int worldX, int worldZ) -> const world::gen::BiomeDefinition& {
                const int localX = worldX - snapshot_->originX;
                const int localZ = worldZ - snapshot_->originZ;
                if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
                    snapshot_->biomes.empty()) {
                    return world::gen::BiomeRegistry::fromName("plains");
                }
                const std::size_t index = static_cast<std::size_t>(localZ) * snapshot_->width + localX;
                return world::gen::BiomeRegistry::fromRawId(snapshot_->biomes[index]);
            }
        };
        world::structure::VillageGenerator::generate(context);
        snapshot_->revision = nextRevision_++;
    }
}

void InGameScreen::applyBlockUpdates() {
    if (!snapshot_) return;
    std::deque<ChunkLoadQueue::BlockUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->blockUpdates);
    }
    bool changed = false;
    for (const auto& update : updates) {
        const int localX = update.x - snapshot_->originX;
        const int localZ = update.z - snapshot_->originZ;
        if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
            update.y < snapshot_->minY || update.y >= snapshot_->minY + snapshot_->height) continue;
        const std::size_t index = (static_cast<std::size_t>(update.y - snapshot_->minY) * snapshot_->depth + localZ) *
                                  snapshot_->width + localX;
        if (snapshot_->blocks[index] == update.state) continue;
        snapshot_->blocks[index] = update.state;
        markBlockAndAdjacentChunksDirty(update.x, update.z);
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::applyChatMessages() {
    std::deque<std::string> messages;
    {
        std::lock_guard<std::mutex> lock(chatMessageQueue_->mutex);
        messages.swap(chatMessageQueue_->messages);
    }
    for (auto& message : messages) {
        chatMessages_.push_back(std::move(message));
        if (chatMessages_.size() > 10) {
            chatMessages_.erase(chatMessages_.begin());
        }
    }
}

void InGameScreen::applyPlayerPositionUpdate() {
    std::optional<ChunkLoadQueue::PlayerPositionUpdate> update;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        update.swap(chunkLoadQueue_->playerPosition);
    }
    if (update) {
        player_.setPositionFromServer(update->x, update->y, update->z, update->yaw, update->pitch);
    }
}

void InGameScreen::applyGameModeUpdate() {
    std::optional<int> gameModeId;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        gameModeId.swap(chunkLoadQueue_->gameModeId);
    }
    if (!gameModeId || *gameModeId < 0 || *gameModeId > 3) return;
    static const char* const gameModes[] = {"survival", "creative", "adventure", "spectator"};
    gameMode_ = gameModes[*gameModeId];
    player_.setGameMode(*gameModeId);
}

void InGameScreen::applyEntityDamageUpdates() {
    std::deque<ChunkLoadQueue::EntityDamageUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityDamageUpdates);
    }
    for (const auto& update : updates) {
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(), [&](const auto& candidate) {
            return candidate && candidate->getId() == update.entityId;
        });
        if (animal == passiveAnimals_.end()) continue;
        (*animal)->applyServerHit(update.health, update.dead, update.x, update.y, update.z,
                      update.velocityX, update.velocityY, update.velocityZ);
        if (update.sprintKnockback) player_.applySuccessfulSprintAttack();
        const std::string feedback = update.dead
            ? std::string("The ") + animalName((*animal)->getKind()) + " died."
            : std::string(update.critical ? "Critical hit: " : update.strong ? "Strong hit: " : "Hit ") +
                animalName((*animal)->getKind()) + " (" +
                std::to_string(static_cast<int>(update.health)) + "/" +
                std::to_string(static_cast<int>((*animal)->getMaxHealth())) + ")";
        chatMessages_.push_back(feedback);
        if (chatMessages_.size() > 10) chatMessages_.erase(chatMessages_.begin());
    }
}

void InGameScreen::unloadChunksOutsideViewDistance() {
    if (!snapshot_ || snapshot_->loadedChunks.empty()) return;

    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);

    bool changed = false;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;

    for (int chunkZ = 0; chunkZ < rows; ++chunkZ) {
        for (int chunkX = 0; chunkX < columns; ++chunkX) {
            const std::size_t chunkIndex = static_cast<std::size_t>(chunkZ) * columns + chunkX;
            if (!snapshot_->loadedChunks[chunkIndex]) continue;

            const int worldChunkX = snapshot_->originX / 16 + chunkX;
            const int worldChunkZ = snapshot_->originZ / 16 + chunkZ;

            const int dx = worldChunkX - centerChunkX;
            const int dz = worldChunkZ - centerChunkZ;

            // Unload chunk if outside circular view distance
            if (!world::ChunkDistance::isWithinCircularViewDistance(dx, dz, watchDistance)) {
                // Clear chunk data (set to air/blocks=0)
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            const std::size_t index = (static_cast<std::size_t>(y) * snapshot_->depth + chunkZ * 16 + z) *
                                                     snapshot_->width + chunkX * 16 + x;
                            snapshot_->blocks[index] = 0; // Air block
                        }
                    }
                }
                snapshot_->loadedChunks[chunkIndex] = 0;
                markChunkAndAdjacentChunksDirty(worldChunkX, worldChunkZ);
                changed = true;
            }
        }
    }

    passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
        [&](const auto& animal) {
            if (!animal) return true;
            const int animalChunkX = static_cast<int>(std::floor(animal->getX() / 16.0));
            const int animalChunkZ = static_cast<int>(std::floor(animal->getZ() / 16.0));
            return !world::ChunkDistance::isWithinCircularViewDistance(
                animalChunkX - centerChunkX, animalChunkZ - centerChunkZ, watchDistance);
        }), passiveAnimals_.end());
    for (auto chunk = spawnedAnimalChunks_.begin(); chunk != spawnedAnimalChunks_.end();) {
        if (!world::ChunkDistance::isWithinCircularViewDistance(
                chunk->first - centerChunkX, chunk->second - centerChunkZ, watchDistance)) {
            chunk = spawnedAnimalChunks_.erase(chunk);
        } else {
            ++chunk;
        }
    }

    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::renderWorld() {
    if (gameRenderer_ && snapshot_) {
        // Calculate camera position based on perspective
        double camX = player_.getX();
        double camY = player_.getY();
        double camZ = player_.getZ();
        float camYaw = player_.getYaw();
        float camPitch = player_.getPitch();
        const auto target = raycastBlock(3.0);

        if (cameraPerspective_ != 0) {
            const double thirdPersonDistance = 4.0;
            if (cameraPerspective_ == 2) {
                camYaw += 180.0f;
                camPitch = -camPitch;
            }

            const double yawRadians = camYaw * (M_PI / 180.0);
            const double pitchRadians = camPitch * (M_PI / 180.0);
            const double horizontalScale = std::cos(pitchRadians);
            const double forwardX = -std::sin(yawRadians) * horizontalScale;
            const double forwardY = -std::sin(pitchRadians);
            const double forwardZ = std::cos(yawRadians) * horizontalScale;
            camX -= forwardX * thirdPersonDistance;
            camY -= forwardY * thirdPersonDistance;
            camZ -= forwardZ * thirdPersonDistance;
        }

        gameRenderer_->render(snapshot_, width_, height_,
                      camX, camY, camZ, camYaw, camPitch,
                      static_cast<float>(gameOptions_.fov),
                      player_.getStandingEyeHeight(),
                      player_.getX(), player_.getY(), player_.getZ(), player_.getYaw(),
                      player_.getLimbAngle(), player_.getLimbDistance(),
                      cameraPerspective_ != 0 && gameMode_ != "spectator",
                      player_.isSneaking(),
                      passiveAnimals_,
                      target.has_value(), target ? target->pos.getX() : 0,
                      target ? target->pos.getY() : 0, target ? target->pos.getZ() : 0,
                      miningHeld_ && miningPosition_.has_value() && miningProgress_ > 0.0,
                      miningPosition_ ? miningPosition_->getX() : 0,
                      miningPosition_ ? miningPosition_->getY() : 0,
                      miningPosition_ ? miningPosition_->getZ() : 0,
                      std::clamp(static_cast<int>(miningProgress_ * 10.0), 0, 9));
        initialMeshSubmitted_ = true;
    }
}

void InGameScreen::render(const DrawContext& context, double /*mouseX*/, double /*mouseY*/) {
    // Render the 3-D world
    renderWorld();

    // --- HUD ---
    if (context.fill) {
        const int cx = width_  / 2;
        const int cy = height_ / 2;
        // Crosshair
        context.fill(cx - 5, cy - 1, 10, 2, 0xffffffff);
        context.fill(cx - 1, cy - 5,  2, 10, 0xffffffff);
    }

    // Render hotbar and HUD
    if (inGameHud_) {
        inGameHud_->render(context, width_, height_);
    }

    if (context.text) {
        const std::string pos =
            "XYZ: " +
            std::to_string(static_cast<int>(player_.getX())) + " / " +
            std::to_string(static_cast<int>(player_.getY())) + " / " +
            std::to_string(static_cast<int>(player_.getZ()));
        context.text(pos, 4, 4, 0xffffffff, false, 2);
        context.text("WASD: move  Space/Shift: up/down  T: chat  Esc: menu",
                     4, height_ - 12, 0xffaaaa00, false, 1);
        if (gameMode_ == "spectator") {
            const int speedPercent = static_cast<int>(std::lround(player_.getSpectatorSpeedMultiplier() * 100.0));
            context.text("Fly speed: " + std::to_string(speedPercent) + "%",
                         4, height_ - 28, 0xffffffffu, false, 1);
        }
    }

    // Display recent chat like the in-game chat HUD.
    const int chatWidth = static_cast<int>((width_ - 4) * std::clamp(gameOptions_.chatWidth, 0.0, 1.0));
    constexpr int chatFontScale = 2;
    constexpr int chatRowHeight = 20;
    const int maxChatMessages = std::min(10, std::max(0, (height_ - 80) / chatRowHeight));
    int chatY = height_ - 64;
    int displayedMessages = 0;
    for (auto message = chatMessages_.rbegin(); message != chatMessages_.rend() && displayedMessages < maxChatMessages;
         ++message, ++displayedMessages, chatY -= chatRowHeight) {
        const int textWidth = context.textWidth ? context.textWidth(*message, chatFontScale)
                                                : static_cast<int>(message->size()) * 6 * chatFontScale;
        const int backgroundWidth = std::min(chatWidth, textWidth + 6);
        if (context.fill) context.fill(2, chatY - 2, backgroundWidth, chatRowHeight, 0x66000000u);
        if (context.text) context.text(*message, 4, chatY, 0xffffffffu, false, chatFontScale);
    }
}

bool InGameScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ESCAPE) {
        openPauseMenu();
        return true;
    }
    if (key == GLFW_KEY_T || key == GLFW_KEY_SLASH) {
        openChatScreen(key == GLFW_KEY_SLASH);
        return true;
    }
    if (key == GLFW_KEY_F5) {
        // Cycle camera perspective: 0=first, 1=third-back, 2=third-front
        cameraPerspective_ = (cameraPerspective_ + 1) % 3;
        return true;
    }
    // Hotbar slot selection (1-9 keys)
    if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        if (gameMode_ == "spectator") return true;
        int slot = key - GLFW_KEY_1;
        if (playerInventory_) {
            playerInventory_->setSelectedSlot(slot);
            auto packet = std::make_shared<network::packet::c2s::play::UpdateSelectedSlotC2SPacket>();
            packet->selectedSlot = slot;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        }
        return true;
    }
    return false;
}

bool InGameScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (gameMode_ == "spectator") return true;
    // Button 0 = left click (break block)
    // Button 1 = right click (place block)
    if (button == 0) {
        constexpr double attackReach = 3.0;
        const auto animalHit = raycastAnimal(attackReach);
        const auto hit = raycastBlock(attackReach);
        double blockDistance = std::numeric_limits<double>::infinity();
        if (hit) {
            const Math::Box playerBounds = player_.getBoundingBox();
            const double eyeX = (playerBounds.x1 + playerBounds.x2) * 0.5;
            const double eyeY = playerBounds.y1 + player_.getStandingEyeHeight();
            const double eyeZ = (playerBounds.z1 + playerBounds.z2) * 0.5;
            const double blockHitX = hit->pos.getX() + hit->hitX;
            const double blockHitY = hit->pos.getY() + hit->hitY;
            const double blockHitZ = hit->pos.getZ() + hit->hitZ;
            const double dx = blockHitX - eyeX;
            const double dy = blockHitY - eyeY;
            const double dz = blockHitZ - eyeZ;
            blockDistance = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        if (animalHit && animalHit->distance <= blockDistance) {
            auto attack = std::make_shared<network::packet::c2s::play::PlayerInteractEntityC2SPacket>();
            attack->entityId = animalHit->animal->getId();
            attack->type = network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType::ATTACK;
            integratedClient_->getNetworkHandler()->sendPacket(attack);
            return true;
        }
        if (gameMode_ == "adventure") return true;
        if (hit) {
            miningHeld_ = true;
            miningPosition_ = hit->pos;
            miningSide_ = hit->side;
            miningProgress_ = 0.0;
            sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::START_DESTROY_BLOCK,
                            hit->pos, hit->side);
            if (gameMode_ == "creative") {
                sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
                                hit->pos, hit->side);
                miningHeld_ = false;
                miningPosition_.reset();
                miningProgress_ = 0.0;
            }
        }
        return true;
    } else if (button == 1) {
        if (gameMode_ == "adventure") return true;
        const auto hit = raycastBlock(3.0);
        if (snapshot_ && hit && playerInventory_) {
            const Math::BlockPos target = hit->pos.offset(hit->side);
            const int localX = target.getX() - snapshot_->originX;
            const int localZ = target.getZ() - snapshot_->originZ;
            const bool insideSnapshot = localX >= 0 && localZ >= 0 && localX < snapshot_->width &&
                localZ < snapshot_->depth && target.getY() >= snapshot_->minY &&
                target.getY() < snapshot_->minY + snapshot_->height;
            const Math::Box placementBounds(target);
            const bool intersectsPlayer = placementBounds.intersects(player_.getBoundingBox());
            const int selectedSlot = playerInventory_->getSelectedSlot();
            inventory::ItemStack stack = playerInventory_->getStack(selectedSlot);
            const auto placeBlockId = inventory::blockIdForItem(stack.item);
            if (insideSnapshot && !intersectsPlayer && !stack.isEmpty() && placeBlockId &&
                snapshot_->getBlock(localX, target.getY(), localZ) == 0) {
                auto packet = std::make_shared<network::packet::c2s::play::PlayerInteractBlockC2CPacket>();
                packet->blockX = hit->pos.getX();
                packet->blockY = hit->pos.getY();
                packet->blockZ = hit->pos.getZ();
                packet->face = static_cast<int>(hit->side);
                packet->hitX = hit->hitX;
                packet->hitY = hit->hitY;
                packet->hitZ = hit->hitZ;
                integratedClient_->getNetworkHandler()->sendPacket(packet);
                if (stack.count > 1) {
                    --stack.count;
                } else {
                    stack = inventory::ItemStack();
                }
                playerInventory_->setStack(selectedSlot, stack);
            }

        }
        return true;
    }
    return false;
}

bool InGameScreen::mouseScrolled(double amount) {
    if (gameMode_ != "spectator" || amount == 0.0) return false;
    player_.adjustSpectatorSpeed(amount);
    return true;
}

bool InGameScreen::mouseReleased(double, double, int button) {
    if (button != 0) return false;
    miningHeld_ = false;
    if (miningPosition_) {
        sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::ABORT_DESTROY_BLOCK,
                        *miningPosition_, miningSide_);
        miningPosition_.reset();
    }
    miningProgress_ = 0.0;
    return true;
}

void InGameScreen::sendBlockAction(
    network::packet::c2s::play::PlayerActionC2SPacket::Action action,
    const Math::BlockPos& pos, Math::Direction side) {
    auto packet = std::make_shared<network::packet::c2s::play::PlayerActionC2SPacket>();
    packet->action = action;
    packet->blockX = pos.getX();
    packet->blockY = pos.getY();
    packet->blockZ = pos.getZ();
    packet->direction = static_cast<int>(side);
    integratedClient_->getNetworkHandler()->sendPacket(packet);
}

std::optional<InGameScreen::BlockRaycastHit> InGameScreen::raycastBlock(double maxDistance) const {
    if (!snapshot_ || maxDistance < 0.0) return std::nullopt;

    const Math::Box playerBounds = player_.getBoundingBox();
    const double startX = (playerBounds.x1 + playerBounds.x2) * 0.5 + blockRayOffset_.x;
    const double startY = playerBounds.y1 + player_.getStandingEyeHeight() + blockRayOffset_.y;
    const double startZ = (playerBounds.z1 + playerBounds.z2) * 0.5 + blockRayOffset_.z;

    // Convert yaw/pitch to direction vector
    float yawRad = player_.getYaw() * (M_PI / 180.0);
    float pitchRad = player_.getPitch() * (M_PI / 180.0);

    double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    double dirY = -std::sin(pitchRad);
    double dirZ = std::cos(yawRad) * std::cos(pitchRad);

    double length = std::sqrt(dirX * dirX + dirY * dirY + dirZ * dirZ);
    if (length == 0.0) return std::nullopt;
    dirX /= length;
    dirY /= length;
    dirZ /= length;

    int blockX = static_cast<int>(std::floor(startX));
    int blockY = static_cast<int>(std::floor(startY));
    int blockZ = static_cast<int>(std::floor(startZ));
    const int stepX = (dirX > 0.0) - (dirX < 0.0);
    const int stepY = (dirY > 0.0) - (dirY < 0.0);
    const int stepZ = (dirZ > 0.0) - (dirZ < 0.0);
    const double deltaX = stepX == 0 ? INFINITY : std::abs(1.0 / dirX);
    const double deltaY = stepY == 0 ? INFINITY : std::abs(1.0 / dirY);
    const double deltaZ = stepZ == 0 ? INFINITY : std::abs(1.0 / dirZ);
    double nextX = stepX > 0 ? (blockX + 1.0 - startX) * deltaX :
                   stepX < 0 ? (startX - blockX) * deltaX : INFINITY;
    double nextY = stepY > 0 ? (blockY + 1.0 - startY) * deltaY :
                   stepY < 0 ? (startY - blockY) * deltaY : INFINITY;
    double nextZ = stepZ > 0 ? (blockZ + 1.0 - startZ) * deltaZ :
                   stepZ < 0 ? (startZ - blockZ) * deltaZ : INFINITY;

    double distance = 0.0;
    Math::Direction enteredSide = Math::Direction::DOWN;
    while (distance <= maxDistance) {
        const int localX = blockX - snapshot_->originX;
        const int localZ = blockZ - snapshot_->originZ;
        if (snapshot_->getBlock(localX, blockY, localZ) != 0) {
            const float hitX = static_cast<float>(std::clamp(startX + dirX * distance - blockX, 0.0, 1.0));
            const float hitY = static_cast<float>(std::clamp(startY + dirY * distance - blockY, 0.0, 1.0));
            const float hitZ = static_cast<float>(std::clamp(startZ + dirZ * distance - blockZ, 0.0, 1.0));
            return BlockRaycastHit{Math::BlockPos(blockX, blockY, blockZ), enteredSide, hitX, hitY, hitZ};
        }

        if (nextX <= nextY && nextX <= nextZ) {
            distance = nextX;
            if (distance > maxDistance) break;
            blockX += stepX;
            nextX += deltaX;
            enteredSide = stepX > 0 ? Math::Direction::WEST : Math::Direction::EAST;
        } else if (nextY <= nextZ) {
            distance = nextY;
            if (distance > maxDistance) break;
            blockY += stepY;
            nextY += deltaY;
            enteredSide = stepY > 0 ? Math::Direction::DOWN : Math::Direction::UP;
        } else {
            distance = nextZ;
            if (distance > maxDistance) break;
            blockZ += stepZ;
            nextZ += deltaZ;
            enteredSide = stepZ > 0 ? Math::Direction::NORTH : Math::Direction::SOUTH;
        }
    }
    return std::nullopt;
}

std::optional<InGameScreen::AnimalRaycastHit> InGameScreen::raycastAnimal(double maxDistance) const {
    const Math::Box playerBounds = player_.getBoundingBox();
    const double startX = (playerBounds.x1 + playerBounds.x2) * 0.5;
    const double startY = playerBounds.y1 + player_.getStandingEyeHeight();
    const double startZ = (playerBounds.z1 + playerBounds.z2) * 0.5;
    const double yaw = player_.getYaw() * (M_PI / 180.0);
    const double pitch = player_.getPitch() * (M_PI / 180.0);
    const double directionX = -std::sin(yaw) * std::cos(pitch);
    const double directionY = -std::sin(pitch);
    const double directionZ = std::cos(yaw) * std::cos(pitch);
    const Math::Vec3d start(startX, startY, startZ);
    const Math::Vec3d end(startX + directionX * maxDistance,
                          startY + directionY * maxDistance,
                          startZ + directionZ * maxDistance);

    std::optional<AnimalRaycastHit> nearest;
    for (const auto& animal : passiveAnimals_) {
        if (!animal || animal->isDead()) continue;
        const auto point = animal->getBoundingBox().rayTrace(start, end);
        if (!point) continue;
        const double dx = point->x - startX;
        const double dy = point->y - startY;
        const double dz = point->z - startZ;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance <= maxDistance && (!nearest || distance < nearest->distance)) {
            nearest = AnimalRaycastHit{animal, distance};
        }
    }
    return nearest;
}

void InGameScreen::spawnPassiveAnimals() {
    if (!snapshot_ || !snapshot_->isValid() || snapshot_->loadedChunks.empty()) return;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;
    for (int chunkZ = 0; chunkZ < rows; ++chunkZ) {
        for (int chunkX = 0; chunkX < columns; ++chunkX) {
            const std::size_t index = static_cast<std::size_t>(chunkZ) * columns + chunkX;
            if (!snapshot_->loadedChunks[index]) continue;
            const int worldChunkX = snapshot_->originX / 16 + chunkX;
            const int worldChunkZ = snapshot_->originZ / 16 + chunkZ;
            if (spawnedAnimalChunks_.count({worldChunkX, worldChunkZ}) != 0) continue;
            std::vector<std::uint16_t> blocks(16 * 16 * 256);
            for (int y = 0; y < 256; ++y) {
                for (int z = 0; z < 16; ++z) {
                    for (int x = 0; x < 16; ++x) {
                        blocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x] =
                            snapshot_->getBlock(chunkX * 16 + x, y, chunkZ * 16 + z);
                    }
                }
            }
            spawnPassiveAnimalsForChunk(worldChunkX, worldChunkZ, blocks);
        }
    }
}

void InGameScreen::spawnPassiveAnimalsForChunk(
    int chunkX, int chunkZ, const std::vector<std::uint16_t>& blocks) {
    const auto spawns = entity::generatePassiveAnimalSpawns(worldSeed_, chunkX, chunkZ, blocks);
    for (const auto& spawn : spawns) {
        const bool exists = std::any_of(passiveAnimals_.begin(), passiveAnimals_.end(), [&](const auto& animal) {
            return animal && animal->getId() == spawn.entityId;
        });
        if (exists) continue;
        auto animal = std::make_shared<entity::PassiveAnimalEntity>(
            spawn.kind, spawn.entityId, spawn.x, spawn.y, spawn.z);
        if (clientWorld_->doesNotCollide(animal->getBoundingBox())) passiveAnimals_.push_back(std::move(animal));
    }
    spawnedAnimalChunks_.insert({chunkX, chunkZ});
}

bool InGameScreen::charTyped(char character) {
    return false;
}

void InGameScreen::openChatScreen(bool commandMode) {
    window_.setCursorLocked(false);
    const auto inGameScreen = std::static_pointer_cast<InGameScreen>(shared_from_this());
    auto chatScreen = std::make_shared<ChatScreen>(
        integratedClient_->getNetworkHandler(),
        [this, inGameScreen]() {
            if (openScreen_) openScreen_(inGameScreen);
        },
        commandMode ? "/" : "",
        gameOptions_.autoSuggestions,
        [inGameScreen]() {
            inGameScreen->applyChatMessages();
            return inGameScreen->chatMessages_;
        },
        [this]() -> server::command::CommandSource {
            server::command::CommandSource source;
            source.worldSeed = worldSeed_;
            source.x = static_cast<int>(player_.getX());
            source.z = static_cast<int>(player_.getZ());
            source.player = &player_;
            return source;
        }
    );
    openScreen_(chatScreen);
}

void InGameScreen::markBlockAndAdjacentChunksDirty(int worldX, int worldZ) {
    const int chunkX = static_cast<int>(std::floor(worldX / 16.0));
    const int chunkZ = static_cast<int>(std::floor(worldZ / 16.0));
    const int localX = worldX - chunkX * 16;
    const int localZ = worldZ - chunkZ * 16;
    const int minOffsetX = localX == 0 ? -1 : 0;
    const int maxOffsetX = localX == 15 ? 1 : 0;
    const int minOffsetZ = localZ == 0 ? -1 : 0;
    const int maxOffsetZ = localZ == 15 ? 1 : 0;
    for (int offsetZ = minOffsetZ; offsetZ <= maxOffsetZ; ++offsetZ) {
        for (int offsetX = minOffsetX; offsetX <= maxOffsetX; ++offsetX) {
            if (gameRenderer_) gameRenderer_->markChunkDirty(chunkX + offsetX, chunkZ + offsetZ);
        }
    }
}

void InGameScreen::markChunkAndAdjacentChunksDirty(int chunkX, int chunkZ) {
    if (!gameRenderer_) return;
    for (int offsetZ = -1; offsetZ <= 1; ++offsetZ) {
        for (int offsetX = -1; offsetX <= 1; ++offsetX) {
            gameRenderer_->markChunkDirty(chunkX + offsetX, chunkZ + offsetZ);
        }
    }
}

void InGameScreen::openPauseMenu() {
    if (!openScreen_) return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    auto menu = std::make_shared<GameMenuScreen>(
        /* resume */        [this, self]() {
            // Re-push InGameScreen so the main loop renders it again;
            // init() re-locks the cursor.
            openScreen_(self);
        },
        /* options */       [this, self]() {
            auto settings = std::make_shared<SettingsScreen>(
                gameOptions_,
                [this, self]() { openPauseMenu(); },  // Return to pause menu
                [this](std::shared_ptr<Screen> s) { openScreen_(s); },
                nullptr,
                [this](bool enabled) { window_.setVSync(enabled); });
            openScreen_(settings);
        },
        /* returnToTitle */ [this]() {
            if (saveHandler_ && snapshot_) saveHandler_->saveChunks(*snapshot_);
            if (returnToTitle_) returnToTitle_();
        }
    );
    openScreen_(menu);
}

} // namespace Client::Gui
