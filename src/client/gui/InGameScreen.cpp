#include "client/gui/InGameScreen.h"
#include "client/MapTextureCache.h"
#include "entity/EntityType.h"
#include "entity/EndCrystalEntity.h"
#include "server/command/LocateCommand.h"
#include "client/gui/GameMenuScreen.h"
#include "client/gui/SettingsScreen.h"
#include "client/gui/ChatScreen.h"
#include "client/gui/DeathScreen.h"
#include "client/gui/ConfirmScreen.h"
#include "util/text/TextPackage.h"
#include "client/gui/screen/ingame/InventoryScreen.h"
#include "client/gui/screen/ingame/CreativeInventoryScreen.h"
#include "client/gui/screen/ingame/ChestScreen.h"
#include "client/gui/screen/ingame/CraftingScreen.h"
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
#include "network/packet/HandSwingC2SPacket.h"
#include "network/packet/UpdatePlayerAbilitiesC2SPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/packet/SetChestSlotC2SPacket.h"
#include "network/packet/SetCraftingSlotC2SPacket.h"
#include "network/packet/CraftResultC2SPacket.h"
#include "network/packet/CloseContainerC2SPacket.h"
#include "network/packet/ClickWindowC2SPacket.h"
#include "network/JavaProtocolMapping.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "util/Logger.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>

namespace Client::Gui {
namespace {

// Java's block reach is ~4.5; the user asked for 3.5 for all interactions.
constexpr double kBlockReach = 3.5;

// JS_CHUNK_DEBUG=1 traces the full chunk pipeline (RX -> queue -> apply ->
// mesh) so missing/ghost chunks can be correlated end to end.
bool chunkTraceEnabled() {
    static const bool enabled = std::getenv("JS_CHUNK_DEBUG") != nullptr;
    return enabled;
}

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

const char* animalName(const entity::PassiveAnimalEntity& animal) {
    if (const auto* def = animal.getType()) {
        const std::string& id = def->identifier;
        return id.c_str() + id.find(':') + 1;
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
                           int worldSpawnX, int worldSpawnY, int worldSpawnZ,
                           double mouseSensitivity, bool invertYMouse,
                           ReturnToTitleCallback returnToTitle,
                           OpenScreenCallback openScreen,
                           const ::world::SavedPlayerPosition* savedPlayer,
                           std::filesystem::path worldIconPath,
                           bool hardcore)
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
    , worldIconPath_(std::move(worldIconPath))
    , worldSpawnX_(worldSpawnX)
    , worldSpawnY_(worldSpawnY)
    , worldSpawnZ_(worldSpawnZ)
    , clientViewDistance_(world::ChunkDistance::clampClientViewDistance(clientViewDistance))
    , mouseSensitivity_(mouseSensitivity)
    , invertYMouse_(invertYMouse)
    , returnToTitle_(std::move(returnToTitle))
    , openScreen_(std::move(openScreen))
    , hardcore_(hardcore)
{
    // Initialize player inventory. Remote Java servers are authoritative:
    // start empty and let Inventory/ContainerSlotUpdate packets fill it —
    // restoring savedPlayer here leaked singleplayer items into multiplayer.
    playerInventory_ = std::make_shared<inventory::PlayerInventory>();
    const bool remoteJava = integratedClient_ &&
        integratedClient_->getNetworkHandler() &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol();
    if (savedPlayer && !remoteJava) {
        // Restore the persisted inventory, resolving registry ids with the
        // namespaced identifier as a fallback (same as the server side).
        for (const ::world::SavedInventoryItem& item : savedPlayer->inventory) {
            if (item.slot < 0 || item.slot >= inventory::PlayerInventory::SLOT_COUNT ||
                item.count <= 0) continue;
            int itemId = item.itemId;
            if (!inventory::ItemRegistry::byId(itemId) && !item.identifier.empty()) {
                if (const auto* def = inventory::ItemRegistry::byIdentifier(item.identifier)) {
                    itemId = def->id;
                }
            }
            if (!inventory::ItemRegistry::byId(itemId)) continue;
            playerInventory_->setSlotByIndex(item.slot, inventory::ItemStack(itemId, item.count));
        }
        playerInventory_->setSelectedSlot(std::clamp(
            savedPlayer->selectedSlot, 0, inventory::PlayerInventory::HOTBAR_SIZE - 1));
    }
    if (remoteJava) {
        // PlayerInventory's ctor seeds test items for local play — a remote
        // server must start with a truly empty inventory.
        playerInventory_->clear();
    }

    // Initialize HUD
    inGameHud_ = std::make_unique<Client::Gui::Hud::InGameHud>(playerInventory_);

    player_.setPosition(spawnX, spawnY, spawnZ, spawnYaw, spawnPitch);
    // Java player NBT Dimension tag decides which world snapshot the client
    // starts with (server DimensionChange packets update it afterwards).
    // Remote servers always report their own dimension via GameJoin /
    // PlayerRespawn — trusting stale local playerdata here could filter out
    // every incoming chunk.
    if (savedPlayer && !remoteJava) {
        dimension_ = static_cast<int>(::world::dimensionFromNbtId(savedPlayer->dimension));
    }
    player_.setGameMode(gameMode_ == "creative" ? 1 : gameMode_ == "adventure" ? 2 :
                        gameMode_ == "spectator" ? 3 : 0);
    player_.initializeMovementTracking();
    const auto chunkLoadQueue = chunkLoadQueue_;
    const auto chatMessageQueue = chatMessageQueue_;
    integratedClient_->setPlayerPositionCallback([chunkLoadQueue](double x, double y, double z, float yaw, float pitch, int flags) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->playerPosition = ChunkLoadQueue::PlayerPositionUpdate{x, y, z, yaw, pitch, flags};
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
                                                             const std::vector<std::uint8_t>& biomes,
                                                             int dimension) {
        LoadedChunk chunk;
        chunk.chunkX = chunkX;
        chunk.chunkZ = chunkZ;
        chunk.dimension = dimension;
        chunk.blocks = blocks;
        chunk.biomes = biomes;

        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->chunks.push_back(std::move(chunk));
        if (chunkTraceEnabled()) {
            ::util::Logger::debug("ChunkNet",
                "RX dim=" + std::to_string(dimension) + " chunk=" +
                std::to_string(chunkX) + "," + std::to_string(chunkZ) +
                " queued=" + std::to_string(chunkLoadQueue->chunks.size()));
        }
    });
    integratedClient_->getNetworkHandler()->setBlockUpdateCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->blockUpdates.push_back({packet.blockX, packet.blockY, packet.blockZ,
                                                 static_cast<std::uint16_t>(packet.blockState),
                                                 packet.dimension});
    });
    integratedClient_->setDimensionChangeCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        // Java DimensionChangeS2CPacket carries the dimension key for all
        // three dimensions — keep the End distinct (was collapsed to 0,
        // which made End chunk packets fail the dimension_ filter and left
        // stale Overworld chunks/meshes visible in the End).
        chunkLoadQueue->pendingDimension = static_cast<int>(
            ::world::dimensionFromName(packet.dimension));
        if (packet.gameMode >= 0 && packet.gameMode <= 3) {
            chunkLoadQueue->gameModeId = packet.gameMode;
        }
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
    integratedClient_->getNetworkHandler()->setEntityPositionCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityPositionUpdates.push_back({packet.id, packet.x, packet.y, packet.z,
                                                         packet.yaw, packet.pitch, packet.onGround});
    });
    integratedClient_->getNetworkHandler()->setEntityVelocityCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityVelocityUpdates.push_back({packet.entityId, packet.velocityX,
                                                         packet.velocityY, packet.velocityZ});
    });
    integratedClient_->getNetworkHandler()->setEntityHeadYawCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityHeadYawUpdates.push_back({packet.entityId, packet.headYaw});
    });
    integratedClient_->getNetworkHandler()->setExplosionCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->explosionUpdates.push_back({packet.playerVelocityX,
                                                    packet.playerVelocityY,
                                                    packet.playerVelocityZ});
    });
    integratedClient_->getNetworkHandler()->setUnloadChunkCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->chunkUnloadUpdates.push_back({packet.chunkX, packet.chunkZ});
    });
    integratedClient_->getNetworkHandler()->setEntitySpawnCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entitySpawnUpdates.push_back({packet.id, static_cast<int>(packet.entityData),
                                                      packet.x, packet.y, packet.z, packet.dimension,
                                                      packet.showBottom});
    });
    integratedClient_->getNetworkHandler()->setEntityDespawnCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityDespawnIds.push_back(packet.entityId);
    });
    integratedClient_->getNetworkHandler()->setInventorySlotUpdateCallback(
        [chunkLoadQueue](int slot, const inventory::ItemStack& stack) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->inventorySlotUpdates.push_back({slot, stack});
        });
    integratedClient_->getNetworkHandler()->setHeldItemChangeCallback(
        [chunkLoadQueue](int slot) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->heldItemSlot = slot;
        });
    integratedClient_->getNetworkHandler()->setHealthUpdateCallback(
        [chunkLoadQueue](float health, int food, float saturation, int air) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->vitals = {health, food, saturation, air};
        });
    integratedClient_->getNetworkHandler()->setDroppedItemSpawnCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->droppedItemSpawns.push_back(
                {packet.entityId, packet.itemId, packet.count, packet.x, packet.y, packet.z,
                 packet.dimension});
        });
    integratedClient_->getNetworkHandler()->setRemotePlayerSpawnCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->remotePlayerSpawns.push_back(
                {packet.entityId, packet.uuidHex, packet.x, packet.y, packet.z,
                 packet.yaw, packet.pitch, packet.dimension});
        });
    integratedClient_->getNetworkHandler()->setPlayerListCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            for (const auto& entry : packet.entries) {
                chunkLoadQueue->playerListUpdates.push_back(
                    {packet.action, entry.uuidHex, entry.name, entry.skinUrl});
            }
        });
    integratedClient_->getNetworkHandler()->setEntityEquipmentCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->equipmentUpdates.push_back(
                {packet.entityId, packet.slot, packet.stack.item, packet.tintColor});
        });
    integratedClient_->getNetworkHandler()->setMapUpdateCallback(
        [](const auto& packet) {
            Client::applyMapUpdate(packet.mapId, packet.scale, packet.startX,
                                   packet.startZ, packet.width, packet.height,
                                   packet.colors.data(), packet.colors.size());
        });
    integratedClient_->getNetworkHandler()->setBossBarCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->bossBarUpdates.push_back(
                {packet.uuid, packet.action, packet.title, packet.health, packet.color,
                 packet.style});
        });
    integratedClient_->getNetworkHandler()->setOpenChestCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            ChunkLoadQueue::OpenChestUpdate update;
            update.x = packet.blockX;
            update.y = packet.blockY;
            update.z = packet.blockZ;
            update.syncId = packet.syncId;
            update.containerSlots = packet.containerSlots;
            update.title = packet.title;
            update.items = packet.items;
            chunkLoadQueue->openChestUpdates.push_back(std::move(update));
        });
    integratedClient_->getNetworkHandler()->setContainerInventoryCallback(
        [chunkLoadQueue](int syncId, const auto& slots) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->containerInventoryUpdates.push_back({syncId, slots});
        });
    integratedClient_->getNetworkHandler()->setContainerSlotUpdateCallback(
        [chunkLoadQueue](int windowSlot, const auto& stack) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->containerSlotUpdates.push_back({windowSlot, stack});
        });
    integratedClient_->getNetworkHandler()->setContainerCloseCallback(
        [chunkLoadQueue](int syncId) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->containerCloseSyncIds.push_back(syncId);
        });
    integratedClient_->getNetworkHandler()->setOpenCraftingCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            ChunkLoadQueue::OpenCraftingUpdate update;
            update.x = packet.blockX;
            update.y = packet.blockY;
            update.z = packet.blockZ;
            update.grid = packet.grid;
            update.result = packet.result;
            chunkLoadQueue->openCraftingUpdates.push_back(std::move(update));
        });
    integratedClient_->getNetworkHandler()->setCraftingResultCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->craftingResultUpdates.push_back({packet.result});
        });
    integratedClient_->getNetworkHandler()->setCraftingCursorCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->craftingCursorUpdates.push_back({packet.carried});
        });

    if (snapshot_) {
        snapshot_->revision = nextRevision_++;
        snapshotCentreX_ = snapshot_->originX + snapshot_->width / 2;
        snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth / 2;
        viewDistanceChanged_ = true;
    }
    // Client-side passive-animal generation disabled: entities are spawned
    // only from server EntitySpawn packets to avoid ghost duplicates.
    // spawnPassiveAnimals();

    // All UI callbacks are registered — release the input gate so packets
    // queued during the remote join handoff (initial Inventory sync, chat,
    // entity spawns) are dispatched now instead of dropped.
    if (remoteJava) {
        integratedClient_->getNetworkHandler()->flushInputBuffer();
    }

}

void InGameScreen::init(int width, int height) {
    Screen::init(width, height);
    window_.setCursorLocked(true);
    // ::util::Logger::info("World", "InGameScreen: entered world (seed=" + std::to_string(worldSeed_) + ")");
}

void InGameScreen::removed() {
    window_.setCursorLocked(false);
    // Chunk persistence is handled by the server's autosave (dirty-chunk
    // tracking); serializing the whole snapshot here stalls the UI thread
    // every time a sub-screen (pause menu, settings, chat) opens.
    if (saveHandler_) {
        world::SavedPlayerPosition position;
        position.x = player_.getX();
        position.y = player_.getY();
        position.z = player_.getZ();
        position.yaw = player_.getYaw();
        position.pitch = player_.getPitch();
        position.onGround = player_.isOnGround();
        position.dimension = ::world::dimensionNbtId(
            static_cast<::world::Dimension>(dimension_));
        if (playerInventory_) {
            position.selectedSlot = playerInventory_->getSelectedSlot();
            for (int slot = 0; slot < inventory::PlayerInventory::SLOT_COUNT; ++slot) {
                const inventory::ItemStack stack = playerInventory_->getSlotByIndex(slot);
                if (stack.isEmpty()) continue;
                world::SavedInventoryItem item;
                item.slot = slot;
                item.itemId = stack.item;
                item.count = stack.count;
                if (const auto* def = inventory::ItemRegistry::byId(stack.item)) {
                    item.identifier = def->identifier;
                }
                position.inventory.push_back(item);
            }
        }
        saveHandler_->savePlayerData(playerUuid_, position);
        saveHandler_->saveWorld(worldSeed_, gameMode_, levelName_, worldSpawnX_, worldSpawnY_, worldSpawnZ_,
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
    const char* tickPhase = "entry";
    try {
    if (swingTicks_ > 0) --swingTicks_;
    // A non-pausing screen (inventory) may be open: the world keeps ticking,
    // but player input is frozen while the cursor is unlocked.
    const bool uiOpen = !window_.isCursorLocked();
    applyPlayerPositionUpdate();
    applyGameModeUpdate();
    applyVitalsUpdate();
    tickPhase = "portal-death-input";

    // Java ClientPlayerEntity.updateNausea: standing inside a nether portal
    // raises the portal-overlay strength (+0.0125/tick); leaving decays it
    // (-0.05/tick). The overlay itself is drawn in renderPortalOverlay.
    {
        bool insidePortal = false;
        if (snapshot_) {
            const int bx = static_cast<int>(std::floor(player_.getX()));
            const int by = static_cast<int>(std::floor(player_.getY()));
            const int bz = static_cast<int>(std::floor(player_.getZ()));
            const auto portalAt = [&](int wx, int wy, int wz) {
                const int lx = wx - snapshot_->originX;
                const int lz = wz - snapshot_->originZ;
                if (lx < 0 || lx >= snapshot_->width || lz < 0 || lz >= snapshot_->depth)
                    return false;
                return block::Blocks::fromRawId(
                    snapshot_->getBlock(lx, wy, lz)).name == "minecraft:nether_portal";
            };
            insidePortal = portalAt(bx, by, bz) || portalAt(bx, by + 1, bz);
        }
        if (insidePortal) {
            portalNausea_ = std::min(1.0f, portalNausea_ + 0.0125f);
        } else {
            portalNausea_ = std::max(0.0f, portalNausea_ - 0.05f);
        }
    }
    // Java DeathScreen: dead players can't move or look; the cursor unlocks
    // so the Respawn button can be clicked, and re-locks on respawn.
    const bool playerDead = isPlayerDead();
    if (playerDead && window_.isCursorLocked()) {
        window_.setCursorLocked(false);
    } else if (!playerDead && deathScreenWasOpen_ && !window_.isCursorLocked()) {
        window_.setCursorLocked(true);
    }
    deathScreenWasOpen_ = playerDead;
    // Java opens DeathScreen once when the player dies; it stays open until
    // respawn or quitting to the title screen.
    if (playerDead && !deathScreenOpened_) {
        deathScreenOpened_ = true;
        openDeathScreen();
    } else if (!playerDead) {
        deathScreenOpened_ = false;
    }
    const bool deadOrUi = playerDead || uiOpen;
    double mouseDeltaX = 0.0;
    double mouseDeltaY = 0.0;
    window_.getMouseDelta(mouseDeltaX, mouseDeltaY);
    if (!deadOrUi) player_.look(mouseDeltaX, mouseDeltaY, mouseSensitivity_, invertYMouse_);
    player_.setInput(!deadOrUi && window_.isKeyDown(GLFW_KEY_W),
                     !deadOrUi && window_.isKeyDown(GLFW_KEY_S),
                     !deadOrUi && window_.isKeyDown(GLFW_KEY_A),
                     !deadOrUi && window_.isKeyDown(GLFW_KEY_D),
                     !deadOrUi && window_.isKeyDown(GLFW_KEY_SPACE),
                     !deadOrUi && window_.isKeyDown(GLFW_KEY_LEFT_SHIFT),
                     !deadOrUi && window_.isKeyDown(GLFW_KEY_LEFT_CONTROL));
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
    tickPhase = "movement-sim";
    // After a long teleport the player can sit outside the snapshot bounds
    // while the new area's chunks are still streaming in — collision would
    // see air everywhere and the player would fall into the void (or get
    // stuck inside unloaded geometry), which looks like frozen movement.
    // Skip the movement sim until the recenter catches up; movement packets
    // still flow so the server keeps an accurate position.
    // Only gate on horizontal bounds: the check exists so a long teleport
    // doesn't simulate movement against not-yet-streamed chunks. Y must NOT
    // gate — falling below minY (void) or above the world still needs the
    // sim, otherwise velocity (knockback) never applies and the player
    // freezes mid-air while the server keeps correcting them.
    bool playerInsideSnapshot = true;
    if (snapshot_) {
        playerInsideSnapshot =
            player_.getX() >= snapshot_->originX &&
            player_.getX() < snapshot_->originX + snapshot_->width &&
            player_.getZ() >= snapshot_->originZ &&
            player_.getZ() < snapshot_->originZ + snapshot_->depth;
    }
    if (playerInsideSnapshot) {
        player_.tickMovement(*clientWorld_);
    }
    // Out of bounds: skip the movement sim but KEEP velocity — Java keeps
    // server velocity across teleports, and wiping it here eats knockback
    // received while arena chunks are still streaming in.
    tickPhase = "abilities";
    // Java ClientPlayerEntity.sendMovementPackets: ability changes (creative
    // fly toggle) are reported via UpdatePlayerAbilitiesC2SPacket.
    if (integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol()) {
        const bool flying = player_.isCreativeFlying();
        if (!abilitiesReported_ || flying != lastReportedFlying_) {
            auto abilities = std::make_shared<
                network::packet::c2s::play::UpdatePlayerAbilitiesC2SPacket>();
            abilities->flying = flying;
            abilities->allowFlying = gameMode_ == "creative" || gameMode_ == "spectator";
            abilities->creativeMode = gameMode_ == "creative";
            abilities->flySpeed = 0.05f;
            abilities->walkSpeed = 0.1f;
            integratedClient_->getNetworkHandler()->sendPacket(abilities);
            lastReportedFlying_ = flying;
            abilitiesReported_ = true;
        }
    }
    tickPhase = "animals";
    entity::ai::AiContext animalContext;
    animalContext.collides = [this](const Math::Box& box) {
        return !clientWorld_->doesNotCollide(box);
    };
    animalContext.getBlockId = [this](int x, int y, int z) -> std::uint16_t {
        if (!snapshot_) return 0;
        const int localX = x - snapshot_->originX;
        const int localZ = z - snapshot_->originZ;
        if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
            y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) return 0;
        return snapshot_->getBlock(localX, y, localZ);
    };
    animalContext.setBlockId = [this](int x, int y, int z, std::uint16_t blockId) -> bool {
        if (!snapshot_) return false;
        const int localX = x - snapshot_->originX;
        const int localZ = z - snapshot_->originZ;
        if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
            y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) return false;
        const std::size_t index = (static_cast<std::size_t>(y - snapshot_->minY) * snapshot_->depth + localZ) *
                                  snapshot_->width + localX;
        {
            std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
            snapshot_->blocks[index] = blockId;
        }
        markBlockAndAdjacentChunksDirty(x, z);
        snapshot_->revision = nextRevision_++;
        return true;
    };
    animalContext.nearestPlayer = [this]() -> std::optional<Math::Vec3d> {
        return Math::Vec3d(player_.getX(), player_.getY(), player_.getZ());
    };
    animalContext.getSlipperiness = [this](const Math::Box& box) -> float {
        return clientWorld_->getGroundSlipperiness(box);
    };
    // JS_TEST_ANIMAL=<type id> spawns one animal 3 blocks in front of the
    // player (debug screenshot helper).
    static bool testAnimalSpawned = false;
    if (!testAnimalSpawned && clientWorld_) {
        testAnimalSpawned = true;
        if (const char* testAnimal = std::getenv("JS_TEST_ANIMAL")) {
            const double yawRad = player_.getYaw() * (M_PI / 180.0);
            const double fx = -std::sin(yawRad), fz = std::cos(yawRad);
            double ax = player_.getX() + fx * 3.0;
            double az = player_.getZ() + fz * 3.0;
            double ay = player_.getY();
            for (int i = 0; i < 12; ++i) {
                const int bx = static_cast<int>(std::floor(ax));
                const int by = static_cast<int>(std::floor(ay - i * 0.5));
                const int bz = static_cast<int>(std::floor(az));
                if (clientWorld_->doesNotCollide(Math::Box(
                        ax - 0.3, static_cast<double>(by), az - 0.3,
                        ax + 0.3, static_cast<double>(by) + 1.8,
                        az + 0.3))) {
                    ay = by;
                    break;
                }
            }
            auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                entity::EntityTypes::idForIdentifier(testAnimal), 987654,
                ax, ay, az);
            animal->setRotation(player_.getYaw() + 180.0f, 0.0f);
            passiveAnimals_.push_back(std::move(animal));
            util::Logger::info("[TestAnimal] spawned " + std::string(testAnimal) +
                               " at (" + std::to_string(ax) + "," +
                               std::to_string(ay) + "," + std::to_string(az) + ")");
        }
    }
    // Only simulate animals within 2 chunks of the player, matching the
    // server's ticking distance; farther animals are frozen until approached.
    const int playerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int playerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    constexpr int tickChunkRadius = 2;
    const auto animalTickStart = std::chrono::steady_clock::now();
    for (const auto& animal : passiveAnimals_) {
        if (!animal || animal->isDead()) continue;
        const int animalChunkX = static_cast<int>(std::floor(animal->getX() / 16.0));
        const int animalChunkZ = static_cast<int>(std::floor(animal->getZ() / 16.0));
        if (std::abs(animalChunkX - playerChunkX) > tickChunkRadius ||
            std::abs(animalChunkZ - playerChunkZ) > tickChunkRadius) continue;
        const auto netIt = animalNetTargets_.find(animal->getId());
        const bool serverDriven = netIt != animalNetTargets_.end() &&
            animalTickStart - netIt->second.lastUpdate < std::chrono::milliseconds(300);
        if (serverDriven) {
            // Server-authoritative: ease toward the latest reported transform.
            // Local AI is skipped so the two simulations can't fight each other.
            const auto& target = netIt->second;
            constexpr double correction = 0.4;
            animal->setPosition(animal->getX() + (target.x - animal->getX()) * correction,
                                animal->getY() + (target.y - animal->getY()) * correction,
                                animal->getZ() + (target.z - animal->getZ()) * correction);
            float yawDiff = target.yaw - animal->getYaw();
            while (yawDiff > 180.0f) yawDiff -= 360.0f;
            while (yawDiff < -180.0f) yawDiff += 360.0f;
            animal->setRotation(animal->getYaw() + yawDiff * static_cast<float>(correction), target.pitch);
            animal->tickStatusEffects();
        } else {
            // No fresh server data (e.g. dedicated servers without animal sim):
            // fall back to local prediction.
            animal->tickWithCollision(animalContext.collides, animalContext);
        }
        animal->updateWalkAnimation();
    }
    passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
        [](const auto& animal) { return !animal || animal->isDead(); }), passiveAnimals_.end());
    tickPhase = "send-movement-packets";
    player_.sendMovementPackets(*integratedClient_);
    // Clip detector: fires once when the player bounding box starts
    // intersecting a collision shape (e.g. falling into a half-block) and
    // names every non-air block the box overlaps.
    if (clientWorld_) {
        const bool inside = !clientWorld_->doesNotCollide(player_.getBoundingBox());
        static bool wasInside = false;
        if (inside != wasInside) {
            wasInside = inside;
            if (inside) {
                const Math::Box& b = player_.getBoundingBox();
                std::string names;
                for (int by = static_cast<int>(std::floor(b.y1));
                     by <= static_cast<int>(std::floor(b.y2)); ++by) {
                    for (int bz = static_cast<int>(std::floor(b.z1));
                         bz <= static_cast<int>(std::floor(b.z2)); ++bz) {
                        for (int bx = static_cast<int>(std::floor(b.x1));
                             bx <= static_cast<int>(std::floor(b.x2)); ++bx) {
                            const std::string n = clientWorld_->blockNameAt(
                                bx + 0.5, by + 0.5, bz + 0.5);
                            if (n != "minecraft:air" && n != "air" &&
                                n.find("air") == std::string::npos)
                                names += n + " ";
                        }
                    }
                }
                ::util::Logger::warn("StuckIn",
                    "pos=(" + std::to_string(player_.getX()) + "," +
                    std::to_string(player_.getY()) + "," +
                    std::to_string(player_.getZ()) + ") blocks: " + names);
            }
        }
    }
    // Diagnostic heartbeat: once per second report whether the movement sim
    // is running and how many move packets reached the network layer. Used
    // to distinguish "server froze us" from "we never sent positions".
    {
        static int heartbeatTick = 0;
        if (++heartbeatTick % 20 == 0) {
            ::util::Logger::info("MoveDbg",
                "pos=(" + std::to_string(player_.getX()) + "," +
                std::to_string(player_.getY()) + "," + std::to_string(player_.getZ()) +
                ") onGround=" + (player_.isOnGround() ? "1" : "0") +
                " insideSnapshot=" + (playerInsideSnapshot ? "1" : "0") +
                " sim=" + (snapshot_ ? "1" : "0") +
                " sent=" + std::to_string(player_.movementPacketsSent()));
        }
    }
    // Dimension change first: packets queued behind it belong to the new
    // dimension and must not be filtered against the old one.
    tickPhase = "apply-dimension-blocks-entities";
    applyDimensionChange();
    applyBlockUpdates();
    applyEntityDamageUpdates();
    applyEntityPositionUpdates();
    applyEntityVelocityUpdates();
    applyEntityHeadYawUpdates();
    updateRemotePlayerLimbs();
    applyExplosionUpdates();
    applyChunkUnloadUpdates();
    applyEntitySpawnUpdates();
    applyEntityDespawnUpdates();
    tickPhase = "apply-inventory-held-dropped-bossbar";
    applyInventorySlotUpdates();
    applyHeldItemUpdate();
    applyDroppedItemSpawnUpdates();
    applyBossBarUpdates();
    tickPhase = "apply-chest-crafting";
    applyOpenChestUpdates();
    applyContainerInventoryUpdates();
    applyContainerSlotUpdates();
    applyContainerCloseUpdates();
    applyOpenCraftingUpdates();
    applyCraftingResultUpdates();
    applyCraftingCursorUpdates();
    tickPhase = "apply-players-list-equipment-chat";
    applyRemotePlayerSpawns();
    applyPlayerListUpdates();
    applyEquipmentUpdates();
    applyChatMessages();

    // Hold-to-attack: while left click is held, repeat the attack ~6 times per
    // second (0.3 progress per 50ms tick), like holding space keeps jumping.
    tickPhase = "attack-mining";
    if (!uiOpen && window_.isMouseButtonDown(GLFW_MOUSE_BUTTON_LEFT) && gameMode_ != "spectator") {
        attackRepeatProgress_ += 0.3;
        if (attackRepeatProgress_ >= 1.0) {
            attackRepeatProgress_ -= 1.0;
            swingTicks_ = 8;
            tryAttackAnimal();
        }
    } else {
        attackRepeatProgress_ = 0.0;
    }

    if (uiOpen && miningPosition_) {
        sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::ABORT_DESTROY_BLOCK,
                        *miningPosition_, miningSide_);
        miningPosition_.reset();
        miningProgress_ = 0.0;
    }
    if (!uiOpen && miningHeld_ && miningPosition_) {
        const auto hit = raycastBlock(kBlockReach);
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
                predictBlock(miningPosition_->getX(), miningPosition_->getY(),
                             miningPosition_->getZ(), 0);
                miningPosition_.reset();
                miningProgress_ = 0.0;
            } else {
                const double hardnessTicks = static_cast<double>(hardness) * (harvestable ? 30.0 : 100.0);
                miningProgress_ += toolSpeed / hardnessTicks;
                if (miningProgress_ >= 1.0) {
                    sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
                                    *miningPosition_, miningSide_);
                    predictBlock(miningPosition_->getX(), miningPosition_->getY(),
                                 miningPosition_->getZ(), 0);
                    miningPosition_.reset();
                    miningProgress_ = 0.0;
                }
            }
        }
    }

    // Tick HUD
    tickPhase = "hud";
    if (inGameHud_) {
        inGameHud_->tick();
    }

    tickPhase = "rechunk";
    if (viewDistanceChanged_) {
        pendingSnapshotViewDistance_ = clientViewDistance_;
        maybeRechunk();
        viewDistanceChanged_ = false;
    }

    maybeRechunk();
    } catch (const std::exception& e) {
        ::util::Logger::error("Tick",
            std::string("phase=") + tickPhase + " threw: " + e.what());
        throw;
    }
}

void InGameScreen::maybeRechunk() {
    if (pendingSnapshot_.valid() &&
        pendingSnapshot_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        if (!pendingSnapshot_.get()) {
            ::util::Logger::error("World", "Chunk loading failed");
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

    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);
    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    const int dx = centerChunkX - pendingCenterChunkX_;
    const int dz = centerChunkZ - pendingCenterChunkZ_;
    const int recenterThreshold = std::max(1, watchDistance / 2);
    const bool shouldRecenter = std::abs(dx) >= recenterThreshold || std::abs(dz) >= recenterThreshold;
    const bool dimensionsChanged = snapshot_->width != (watchDistance * 2 + 1) * 16;
    if (!viewDistanceChanged_ && !shouldRecenter && !dimensionsChanged) return;

    // A long teleport (server moved us across the map) must recenter even
    // while chunks are still streaming in — otherwise the snapshot stays
    // centred on the old location, the player is outside its bounds, and
    // collision sees air everywhere so movement appears frozen/stuck. Chunks
    // that arrive early are preserved by heldChunks and promoted below.
    const bool longTeleport = std::abs(dx) >= watchDistance || std::abs(dz) >= watchDistance;
    if (!longTeleport) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        if (!chunkLoadQueue_->chunks.empty()) return;
    }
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

    int droppedByRadius = 0;
    if (snapshot_ && !snapshot_->loadedChunks.empty()) {
        for (int oldChunkZ = 0; oldChunkZ < snapshot_->depth / 16; ++oldChunkZ) {
            for (int oldChunkX = 0; oldChunkX < snapshot_->width / 16; ++oldChunkX) {
                const std::size_t oldChunkIndex = static_cast<std::size_t>(oldChunkZ) * (snapshot_->width / 16) + oldChunkX;
                if (!snapshot_->loadedChunks[oldChunkIndex]) continue;
                const int worldChunkX = snapshot_->originX / 16 + oldChunkX;
                const int worldChunkZ = snapshot_->originZ / 16 + oldChunkZ;
                const int distanceX = worldChunkX - centerChunkX;
                const int distanceZ = worldChunkZ - centerChunkZ;
                if (!world::ChunkDistance::isWithinCircularViewDistance(distanceX, distanceZ, radius)) {
                    ++droppedByRadius;
                    continue;
                }
                const int newChunkX = worldChunkX - expanded->originX / 16;
                const int newChunkZ = worldChunkZ - expanded->originZ / 16;
                if (newChunkX < 0 || newChunkX >= expanded->width / 16 ||
                    newChunkZ < 0 || newChunkZ >= expanded->depth / 16) continue;
                const std::size_t newChunkIndex = static_cast<std::size_t>(newChunkZ) *
                    (expanded->width / 16) + newChunkX;
                expanded->loadedChunks[newChunkIndex] = 1;
                // Copy row-by-row (16 blocks per row) instead of per-block
                // getBlock calls; recenters copy hundreds of chunks.
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        const std::uint16_t* source = &snapshot_->blocks[
                            (static_cast<std::size_t>(y) * snapshot_->depth + oldChunkZ * 16 + z) *
                            snapshot_->width + oldChunkX * 16];
                        std::uint16_t* destination = &expanded->blocks[
                            (static_cast<std::size_t>(y) * expanded->depth + newChunkZ * 16 + z) *
                            expanded->width + newChunkX * 16];
                        std::memcpy(destination, source, 16 * sizeof(std::uint16_t));
                    }
                }
                for (int z = 0; z < 16; ++z) {
                    std::memcpy(&expanded->biomes[static_cast<std::size_t>(newChunkZ * 16 + z) * expanded->width +
                                           newChunkX * 16],
                                &snapshot_->biomes[static_cast<std::size_t>(oldChunkZ * 16 + z) * snapshot_->width +
                                                   oldChunkX * 16],
                                16 * sizeof(std::uint8_t));
                }
            }
        }
    }
    expanded->revision = nextRevision_++;
    snapshot_ = std::move(expanded);
    if (chunkTraceEnabled() && droppedByRadius > 0) {
        ::util::Logger::debug("ChunkNet",
            "RECENTER dropped " + std::to_string(droppedByRadius) +
            " out-of-radius chunk(s) — server will resend if they re-enter view");
    }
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
    // Drop every chunk queued for a dimension that is neither current nor
    // pending — they can arrive late from a previous dimension's chunk
    // manager. Chunks for the PENDING dimension must be kept: the server
    // starts streaming the destination dimension immediately, so its
    // packets reach this queue before pendingDimension flips dimension_,
    // and erasing them here left the first view of a new dimension
    // permanently holey (ghost chunks the player falls through).
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        const int keepDimension = chunkLoadQueue_->pendingDimension.value_or(dimension_);
        auto& queued = chunkLoadQueue_->chunks;
        const auto before = queued.size();
        queued.erase(std::remove_if(queued.begin(), queued.end(),
            [this, keepDimension](const LoadedChunk& chunk) {
                return chunk.dimension != dimension_ && chunk.dimension != keepDimension;
            }),
            queued.end());
        if (chunkTraceEnabled() && queued.size() != before) {
            ::util::Logger::debug("ChunkNet",
                "PREFILTER dropped " + std::to_string(before - queued.size()) +
                " stale-dimension chunk(s) (current=" + std::to_string(dimension_) +
                " pending=" + (chunkLoadQueue_->pendingDimension ?
                    std::to_string(*chunkLoadQueue_->pendingDimension) : "none") + ")");
        }
    }
    // Promote held chunks that are now inside the snapshot (recenters and
    // dimension changes move the bounds under them). Chunks absurdly far
    // from the snapshot centre are dropped — the server erases them from
    // sentChunks_ once they leave its needed-set and resends on approach.
    if (snapshot_) {
        const int snapCenterX = snapshot_->originX / 16 + snapshot_->width / 32;
        const int snapCenterZ = snapshot_->originZ / 16 + snapshot_->depth / 32;
        const int farMargin =
            world::ChunkDistance::getServerWatchDistance(clientViewDistance_) * 4;
        int promoted = 0, droppedFar = 0, stillHeld = 0;
        {
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            auto& held = chunkLoadQueue_->heldChunks;
            for (auto it = held.begin(); it != held.end();) {
                const int lx = it->chunkX * 16 - snapshot_->originX;
                const int lz = it->chunkZ * 16 - snapshot_->originZ;
                const bool inBounds = lx >= 0 && lz >= 0 &&
                    lx + 16 <= snapshot_->width && lz + 16 <= snapshot_->depth &&
                    it->blocks.size() == 16 * 16 * 256;
                if (inBounds && it->dimension == static_cast<std::uint8_t>(dimension_)) {
                    chunkLoadQueue_->chunks.push_back(std::move(*it));
                    it = held.erase(it);
                    ++promoted;
                    continue;
                }
                const int ddx = it->chunkX - snapCenterX;
                const int ddz = it->chunkZ - snapCenterZ;
                if (ddx * ddx + ddz * ddz > farMargin * farMargin) {
                    if (chunkTraceEnabled()) {
                        ::util::Logger::debug("ChunkNet",
                            "DROP held-far dim=" + std::to_string(it->dimension) +
                            " chunk=" + std::to_string(it->chunkX) + "," +
                            std::to_string(it->chunkZ));
                    }
                    it = held.erase(it);
                    ++droppedFar;
                    continue;
                }
                ++it;
            }
            stillHeld = static_cast<int>(held.size());
        }
        if (chunkTraceEnabled() && (promoted > 0 || droppedFar > 0)) {
            ::util::Logger::debug("ChunkNet",
                "HELD scan: promoted=" + std::to_string(promoted) +
                " droppedFar=" + std::to_string(droppedFar) +
                " stillHeld=" + std::to_string(stillHeld));
        }
    }
    // Apply several queued chunks per tick so a fresh view distance fills in
    // quickly instead of one chunk every 50 ms.
    bool changed = false;
    for (int count = 0; count < 16; ++count) {
        LoadedChunk chunk;
        {
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            if (chunkLoadQueue_->chunks.empty()) break;
            chunk = std::move(chunkLoadQueue_->chunks.front());
            chunkLoadQueue_->chunks.pop_front();
        }
        // Chunks for another dimension are held, not dropped: on a
        // dimension change the server starts streaming the destination
        // dimension immediately, so its packets can reach this queue before
        // pendingDimension flips dimension_ — discarding them here left the
        // first view of a new dimension permanently holey. Genuinely stale
        // chunks are purged by the dimension-change handler's queue filter.
        if (chunk.dimension != dimension_) {
            if (chunkTraceEnabled()) {
                ::util::Logger::debug("ChunkNet",
                    "HOLD dim=" + std::to_string(chunk.dimension) +
                    " (current=" + std::to_string(dimension_) + ") chunk=" +
                    std::to_string(chunk.chunkX) + "," + std::to_string(chunk.chunkZ));
            }
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            chunkLoadQueue_->heldChunks.push_back(std::move(chunk));
            continue;
        }
        const int localX = chunk.chunkX * 16 - snapshot_->originX;
        const int localZ = chunk.chunkZ * 16 - snapshot_->originZ;
        if (localX < 0 || localZ < 0 || localX + 16 > snapshot_->width || localZ + 16 > snapshot_->depth ||
            chunk.blocks.size() != 16 * 16 * 256) {
            // Out-of-bounds or malformed chunks are HELD, not cycled: packets
            // legitimately arrive while the snapshot is still recentering
            // (or during the 16x16 stub after a dimension change), and the
            // server marks them "sent" so they must not be lost. Held chunks
            // are re-checked every tick below and promoted once in bounds —
            // far ones are dropped since the server resends on re-entry.
            if (chunk.blocks.size() == 16 * 16 * 256 &&
                chunk.dimension == dimension_) {
                if (chunkTraceEnabled()) {
                    ::util::Logger::debug("ChunkNet",
                        "HOLD oob dim=" + std::to_string(chunk.dimension) +
                        " chunk=" + std::to_string(chunk.chunkX) + "," +
                        std::to_string(chunk.chunkZ));
                }
                std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
                chunkLoadQueue_->heldChunks.push_back(std::move(chunk));
            } else if (chunkTraceEnabled()) {
                ::util::Logger::debug("ChunkNet",
                    "DROP bad-size dim=" + std::to_string(chunk.dimension) +
                    " chunk=" + std::to_string(chunk.chunkX) + "," +
                    std::to_string(chunk.chunkZ) +
                    " blocks=" + std::to_string(chunk.blocks.size()));
            }
            continue;
        }
        // The server already merged disk state into the chunk data it sent;
        // reloading from disk here would only risk reverting newer edits.
        {
            std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
            for (int y = 0; y < 256; ++y) {
                for (int z = 0; z < 16; ++z) {
                    const std::size_t destination =
                        (static_cast<std::size_t>(y) * snapshot_->depth + localZ + z) * snapshot_->width + localX;
                    const std::size_t source = (static_cast<std::size_t>(y) * 16 + z) * 16;
                    std::copy_n(chunk.blocks.begin() + source, 16, snapshot_->blocks.begin() + destination);
                }
            }
        }
        if (chunk.biomes.size() == 256) {
            for (int z = 0; z < 16; ++z) {
                std::copy_n(chunk.biomes.begin() + z * 16, 16,
                            snapshot_->biomes.begin() + static_cast<std::size_t>(localZ + z) * snapshot_->width + localX);
            }
        }
        // Client-side animal generation disabled (server packets are authoritative).
        // spawnPassiveAnimalsForChunk(chunk.chunkX, chunk.chunkZ, chunk.blocks);
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * (snapshot_->width / 16) + localX / 16;
        snapshot_->loadedChunks[chunkIndex] = 1;
        markChunkAndAdjacentChunksDirty(chunk.chunkX, chunk.chunkZ);
        if (chunkTraceEnabled()) {
            ::util::Logger::debug("ChunkNet",
                "APPLY dim=" + std::to_string(chunk.dimension) + " chunk=" +
                std::to_string(chunk.chunkX) + "," + std::to_string(chunk.chunkZ));
        }
        changed = true;
    }
    if (changed) {
        // spawnPassiveAnimals();
        // Structures (villages etc.) are already baked into the chunks the
        // server sends — re-running VillageGenerator here stamped templates
        // over the whole snapshot once per applied chunk, which dominated
        // chunk-load time.
        snapshot_->revision = nextRevision_++;
    }
}

void InGameScreen::predictBlock(int x, int y, int z, std::uint16_t state) {
    if (!snapshot_) return;
    const int localX = x - snapshot_->originX;
    const int localZ = z - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
        y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) return;
    const std::size_t index = (static_cast<std::size_t>(y - snapshot_->minY) * snapshot_->depth + localZ) *
                              snapshot_->width + localX;
    if (snapshot_->blocks[index] == state) return;
    {
        std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
        snapshot_->blocks[index] = state;
    }
    markBlockAndAdjacentChunksDirty(x, z);
    snapshot_->revision = nextRevision_++;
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
        if (update.dimension != dimension_) continue;
        const int localX = update.x - snapshot_->originX;
        const int localZ = update.z - snapshot_->originZ;
        if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
            update.y < snapshot_->minY || update.y >= snapshot_->minY + snapshot_->height) continue;
        const std::size_t index = (static_cast<std::size_t>(update.y - snapshot_->minY) * snapshot_->depth + localZ) *
                                  snapshot_->width + localX;
        if (snapshot_->blocks[index] == update.state) continue;
        {
            std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
            snapshot_->blocks[index] = update.state;
        }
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
        // Rubber-band diagnostic: log large corrections with the blocks
        // under the feet so we can see what the floor actually is.
        if (clientWorld_) {
            const double dx = update->x - player_.getX();
            const double dy = update->y - player_.getY();
            const double dz = update->z - player_.getZ();
            const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (dist > 0.5) {
                const double bx = player_.getX();
                const double by = player_.getY();
                const double bz = player_.getZ();
                const auto& vel = player_.getVelocity();
                ::util::Logger::warn("RubberBand",
                    "correction dist=" + std::to_string(dist) +
                    " from=(" + std::to_string(bx) + "," + std::to_string(by) +
                    "," + std::to_string(bz) + ") to=(" +
                    std::to_string(update->x) + "," + std::to_string(update->y) +
                    "," + std::to_string(update->z) + ")" +
                    " vel=(" + std::to_string(vel.x) + "," +
                    std::to_string(vel.y) + "," + std::to_string(vel.z) + ")" +
                    " onGround=" + std::to_string(player_.isOnGround()) +
                    " floor-1=" + clientWorld_->blockNameAt(bx, by - 1.0, bz) +
                    " floor-0.05=" + clientWorld_->blockNameAt(bx, by - 0.05, bz) +
                    " floor+0.5=" + clientWorld_->blockNameAt(bx, by + 0.5, bz));
            }
        }
        // Vanilla keeps simulating through server corrections — locking
        // input (the old movementLocked_ hack) made anticheat freezes and
        // legit arena teleports feel like total input loss.
        player_.setPositionFromServer(update->x, update->y, update->z, update->yaw, update->pitch,
                                      update->flags);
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
    ::util::Logger::info("GameMode", "server set gamemode=" + std::string(gameModes[*gameModeId]) +
                         " (id=" + std::to_string(*gameModeId) + ")");
    gameMode_ = gameModes[*gameModeId];
    player_.setGameMode(*gameModeId);
}

void InGameScreen::applyVitalsUpdate() {
    if (!inGameHud_) return;
    // Java: status bars only in survival/adventure.
    inGameHud_->setStatusBarsVisible(gameMode_ == "survival" || gameMode_ == "adventure");
    std::optional<ChunkLoadQueue::VitalsUpdate> vitals;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        vitals.swap(chunkLoadQueue_->vitals);
    }
    if (vitals) {
        inGameHud_->setVitals(vitals->health, vitals->food, vitals->saturation, vitals->air);
        playerHealth_ = vitals->health;
    }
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
            ? std::string("The ") + animalName(**animal) + " died."
            : std::string(update.critical ? "Critical hit: " : update.strong ? "Strong hit: " : "Hit ") +
                animalName(**animal) + " (" +
                std::to_string(static_cast<int>(update.health)) + "/" +
                std::to_string(static_cast<int>((*animal)->getMaxHealth())) + ")";
        chatMessages_.push_back(feedback);
        if (chatMessages_.size() > 10) chatMessages_.erase(chatMessages_.begin());
        ::util::Logger::info("Combat", feedback);
    }
}

void InGameScreen::applyEntityPositionUpdates() {
    std::deque<ChunkLoadQueue::EntityPositionUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityPositionUpdates);
    }
    if (!updates.empty()) receivedEntityPositions_ = true;
    for (const auto& update : updates) {
        // Remote players share EntityPositionS2CPacket — check first since
        // their ids sit in the same small-integer range as animals.
        const auto remotePlayer = remotePlayers_.find(update.entityId);
        if (remotePlayer != remotePlayers_.end()) {
            RemotePlayer& rp = remotePlayer->second;
            // Java updateTrackedPositionAndAngles: store the target and ease
            // toward it over 3 ticks. Large jumps (teleports) snap instead.
            const double ldx = update.x - rp.x;
            const double ldy = update.y - rp.y;
            const double ldz = update.z - rp.z;
            if (ldx * ldx + ldy * ldy + ldz * ldz > 64.0) {
                rp.x = update.x; rp.y = update.y; rp.z = update.z;
                rp.yaw = update.yaw; rp.pitch = update.pitch;
                rp.lerpSteps = 0;
            } else {
                rp.lerpX = update.x; rp.lerpY = update.y; rp.lerpZ = update.z;
                rp.lerpYaw = update.yaw; rp.lerpPitch = update.pitch;
                rp.lerpSteps = 3;
            }
            continue;
        }
        // Dropped item entities share EntityPositionS2CPacket with ids in a
        // separate range (server kDroppedItemIdBase = 1,000,000). Passive
        // animal ids start at 1,000,000,000 — the upper bound keeps their
        // position updates out of the item branch, otherwise animalNetTargets_
        // stays empty and the raycast freshness filter rejects every animal.
        if (update.entityId >= 1000000 && update.entityId < 1000000000) {
            const auto item = std::find_if(droppedItems_.begin(), droppedItems_.end(),
                [&](const auto& candidate) { return candidate && candidate->getId() == update.entityId; });
            if (item != droppedItems_.end()) {
                (*item)->setPosition(update.x, update.y, update.z);
            }
            continue;
        }
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(), [&](const auto& candidate) {
            return candidate && candidate->getId() == update.entityId;
        });
        if (animal == passiveAnimals_.end() || (*animal)->isDead()) continue;
        auto& target = animalNetTargets_[update.entityId];
        target.x = update.x;
        target.y = update.y;
        target.z = update.z;
        target.yaw = update.yaw;
        target.pitch = update.pitch;
        target.lastUpdate = std::chrono::steady_clock::now();
        // Only snap on genuine teleports (>8 blocks); normal drift is eased
        // toward in tick() so corrections never visibly pop.
        const double dx = update.x - (*animal)->getX();
        const double dy = update.y - (*animal)->getY();
        const double dz = update.z - (*animal)->getZ();
        if (dx * dx + dy * dy + dz * dz > 64.0) {
            (*animal)->setPosition(update.x, update.y, update.z, update.yaw, update.pitch);
        }
    }
    // Drop targets for animals that left the world.
    for (auto it = animalNetTargets_.begin(); it != animalNetTargets_.end();) {
        const bool alive = std::any_of(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& animal) { return animal && animal->getId() == it->first; });
        if (alive) {
            ++it;
        } else {
            it = animalNetTargets_.erase(it);
        }
    }
}

void InGameScreen::applyEntityVelocityUpdates() {
    std::deque<ChunkLoadQueue::EntityVelocityUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityVelocityUpdates);
    }
    for (const auto& update : updates) {
        // The server also sends velocity for the local player (knockback,
        // fireballs, explosions) — Java applies it via setVelocityClient.
        // Without this our simulated position diverges and the server
        // rubber-bands us every tick ("lag back", can't move/look).
        if (update.entityId == ownEntityId_ ||
            (ownEntityId_ < 0 && update.entityId == player_.getId())) {
            player_.setVelocityClient(update.x, update.y, update.z);
            continue;
        }
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& candidate) { return candidate && candidate->getId() == update.entityId; });
        if (animal != passiveAnimals_.end()) {
            (*animal)->setVelocity(update.x, update.y, update.z);
            continue;
        }
        const auto item = std::find_if(droppedItems_.begin(), droppedItems_.end(),
            [&](const auto& candidate) { return candidate && candidate->getId() == update.entityId; });
        if (item != droppedItems_.end()) {
            (*item)->setVelocity(update.x, update.y, update.z);
        }
    }
}

void InGameScreen::applyEntityHeadYawUpdates() {
    std::deque<ChunkLoadQueue::EntityHeadYawUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityHeadYawUpdates);
    }
    // Java LivingEntity.updateTrackedHeadRotation(yaw, 3): the head eases
    // toward the new look direction over the next few ticks.
    for (const auto& update : updates) {
        const auto it = remotePlayers_.find(update.entityId);
        if (it == remotePlayers_.end()) continue;
        it->second.lerpHeadYaw = update.headYaw;
        it->second.headYawSteps = 3;
    }
}

void InGameScreen::applyExplosionUpdates() {
    std::deque<ChunkLoadQueue::ExplosionUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->explosionUpdates);
    }
    // Java ClientPlayNetworkHandler.onExplosion: playerVelocity is ADDED
    // to the player's current velocity (unlike EntityVelocity which sets).
    for (const auto& update : updates) {
        player_.addVelocity(update.x, update.y, update.z);
    }
}

void InGameScreen::applyChunkUnloadUpdates() {
    std::deque<ChunkLoadQueue::ChunkUnloadUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->chunkUnloadUpdates);
    }
    if (!snapshot_) return;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;
    const int originChunkX = snapshot_->originX / 16;
    const int originChunkZ = snapshot_->originZ / 16;
    bool changed = false;
    for (const auto& update : updates) {
        const int localX = update.chunkX - originChunkX;
        const int localZ = update.chunkZ - originChunkZ;
        if (localX < 0 || localZ < 0 || localX >= columns || localZ >= rows) continue;
        const std::size_t index = static_cast<std::size_t>(localZ) * columns + localX;
        if (index >= snapshot_->loadedChunks.size() || !snapshot_->loadedChunks[index]) continue;
        // loadedChunks gates both the mesh builder and collision — clearing
        // the flag unloads render + physics without touching block data.
        snapshot_->loadedChunks[index] = 0;
        markBlockAndAdjacentChunksDirty(update.chunkX * 16, update.chunkZ * 16);
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void InGameScreen::applyEntitySpawnUpdates() {
    std::deque<ChunkLoadQueue::EntitySpawnUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entitySpawnUpdates);
        // Promote held spawns whose dimension has since become current
        // (dimension_ flips a tick after the change packet arrives).
        for (auto it = chunkLoadQueue_->heldEntitySpawns.begin();
             it != chunkLoadQueue_->heldEntitySpawns.end();) {
            if (it->dimension == dimension_) {
                updates.push_back(*it);
                it = chunkLoadQueue_->heldEntitySpawns.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const auto& update : updates) {
        if (update.dimension != dimension_) {
            // Arrived before the dimension switch completed — hold it
            // like heldChunks instead of dropping a spawn the server
            // already considers delivered (invisible dragon bug).
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            if (chunkLoadQueue_->heldEntitySpawns.size() < 512)
                chunkLoadQueue_->heldEntitySpawns.push_back(update);
            continue;
        }
        receivedEntitySpawns_ = true;
        serverSpawnedAnimalIds_.insert(update.entityId);
        const bool exists = std::any_of(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& animal) { return animal && animal->getId() == update.entityId; });
        if (exists) continue;
        // entityData is the EntityTypes registry raw id — arbitrary types.
        std::shared_ptr<entity::PassiveAnimalEntity> animal;
        const auto* typeDef = entity::EntityTypes::byId(update.kind);
        if (typeDef && typeDef->identifier == "minecraft:ender_crystal") {
            // Java EnderCrystalEntity — dedicated class carrying
            // SHOW_BOTTOM/BEAM_TARGET instead of generic animal state.
            auto crystal = std::make_shared<entity::EndCrystalEntity>(
                update.kind, update.entityId, update.x, update.y, update.z);
            crystal->setShowBottom(update.showBottom);
            animal = std::move(crystal);
        } else {
            animal = std::make_shared<entity::PassiveAnimalEntity>(
                update.kind, update.entityId, update.x, update.y, update.z);
        }
        passiveAnimals_.push_back(std::move(animal));
    }
    // Once the server's spawn stream is flowing, any locally-predicted animal
    // the server never confirmed is a ghost — remove it so it cannot be seen
    // or attacked. Confirmed animals are always in serverSpawnedAnimalIds_.
    if (receivedEntitySpawns_) {
        passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& animal) {
                return !animal || serverSpawnedAnimalIds_.count(animal->getId()) == 0;
            }), passiveAnimals_.end());
    }
}

void InGameScreen::applyEntityDespawnUpdates() {
    std::deque<int> ids;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        ids.swap(chunkLoadQueue_->entityDespawnIds);
    }
    for (const int id : ids) {
        serverSpawnedAnimalIds_.erase(id);
        passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& animal) { return !animal || animal->getId() == id; }),
            passiveAnimals_.end());
        animalNetTargets_.erase(id);
        remotePlayers_.erase(id);
        pendingEquipment_.erase(id);
        droppedItems_.erase(std::remove_if(droppedItems_.begin(), droppedItems_.end(),
            [&](const auto& item) { return !item || item->getId() == id; }),
            droppedItems_.end());
    }
}

void InGameScreen::applyRemotePlayerSpawns() {
    std::deque<ChunkLoadQueue::RemotePlayerSpawnUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->remotePlayerSpawns);
    }
    for (const auto& update : updates) {
        if (update.dimension != dimension_) continue;
        RemotePlayer& player = remotePlayers_[update.entityId];
        player.entityId = update.entityId;
        player.uuidHex = update.uuidHex;
        player.x = update.x;
        player.y = update.y;
        player.z = update.z;
        player.yaw = update.yaw;
        player.pitch = update.pitch;
        player.dimension = update.dimension;
        player.limbPrevX = update.x;
        player.limbPrevZ = update.z;
        player.lerpX = update.x;
        player.lerpY = update.y;
        player.lerpZ = update.z;
        player.lerpYaw = update.yaw;
        player.lerpPitch = update.pitch;
        player.lerpSteps = 0;
        // Java LivingEntity: headYaw starts at the spawn yaw.
        player.headYaw = update.yaw;
        player.lerpHeadYaw = update.yaw;
        player.headYawSteps = 0;
        // Equipment that arrived before the spawn packet.
        if (const auto pending = pendingEquipment_.find(update.entityId);
            pending != pendingEquipment_.end()) {
            for (int slot = 0; slot < 6; ++slot) {
                player.equipment[slot] = pending->second[slot];
                if (slot >= 2 && slot <= 5) {
                    player.armor[slot - 2] = resolveArmorPiece(
                        pending->second[slot].itemId, slot,
                        pending->second[slot].tintColor);
                }
            }
            pendingEquipment_.erase(pending);
        }
        // Resolve display name/skin if the player list already knows this UUID.
        if (player.uuidHex.size() == 32) {
            if (const auto it = playerList_.find(player.uuidHex); it != playerList_.end()) {
                if (player.name.empty()) player.name = it->second.name;
                if (player.skinTexture.empty() && !it->second.skinUrl.empty()) {
                    player.skinTexture = requestSkinTexture(it->second.skinUrl, player.uuidHex);
                }
            }
        }
    }
}

void InGameScreen::applyPlayerListUpdates() {
    std::deque<ChunkLoadQueue::PlayerListUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->playerListUpdates);
    }
    for (const auto& update : updates) {
        if (update.uuidHex.size() != 32) continue;
        if (update.action == 4) { // REMOVE_PLAYER
            playerList_.erase(update.uuidHex);
            for (auto& [id, player] : remotePlayers_) {
                (void)id;
                if (player.uuidHex == update.uuidHex) player.name.clear();
            }
            continue;
        }
        auto& entry = playerList_[update.uuidHex];
        if (update.action == 0) { // ADD_PLAYER
            if (!update.name.empty()) entry.name = update.name;
            if (!update.skinUrl.empty()) entry.skinUrl = update.skinUrl;
        }
        // Propagate to players already spawned under this UUID.
        for (auto& [id, player] : remotePlayers_) {
            (void)id;
            if (player.uuidHex != update.uuidHex) continue;
            if (player.name.empty() && !entry.name.empty()) player.name = entry.name;
            if (player.skinTexture.empty() && !entry.skinUrl.empty()) {
                player.skinTexture = requestSkinTexture(entry.skinUrl, player.uuidHex);
            }
        }
    }
}

Render::ArmorPieceView InGameScreen::resolveArmorPiece(int itemId, int javaSlot,
                                                     int tintColor) const {
    Render::ArmorPieceView piece;
    if (itemId <= 0 || javaSlot < 2 || javaSlot > 5) return piece;
    const auto* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return piece;
    std::string id = def->identifier;
    constexpr std::string_view prefix = "minecraft:";
    if (id.rfind(prefix.data(), 0) == 0) id.erase(0, prefix.size());
    // javaSlot: 2=feet->_boots, 3=legs->_leggings, 4=chest->_chestplate, 5=head->_helmet
    static const char* const suffixes[] = {"_boots", "_leggings", "_chestplate", "_helmet"};
    const char* suffix = suffixes[javaSlot - 2];
    const std::size_t suffixLen = std::strlen(suffix);
    if (id.size() <= suffixLen ||
        id.compare(id.size() - suffixLen, suffixLen, suffix) != 0) {
        return piece;
    }
    std::string material = id.substr(0, id.size() - suffixLen);
    if (material == "golden") material = "gold"; // texture is gold_layer_*
    static const std::unordered_set<std::string> materials = {
        "leather", "chainmail", "iron", "gold", "diamond", "turtle"};
    if (!materials.count(material)) return piece;
    piece.slot = javaSlot;
    piece.texture = "minecraft/textures/models/armor/" + material + "_layer_" +
                    (javaSlot == 3 ? "2" : "1") + ".png";
    if (material == "leather" && tintColor >= 0) {
        piece.r = static_cast<float>((tintColor >> 16) & 0xFF) / 255.0f;
        piece.g = static_cast<float>((tintColor >> 8) & 0xFF) / 255.0f;
        piece.b = static_cast<float>(tintColor & 0xFF) / 255.0f;
    }
    return piece;
}

void InGameScreen::updateRemotePlayerLimbs() {
    // Java LivingEntity lerp block (field_6210): while steps remain, move a
    // 1/steps fraction toward the tracked target each tick; yaw wraps.
    for (auto& [id, player] : remotePlayers_) {
        (void)id;
        if (player.lerpSteps > 0) {
            const double inv = 1.0 / player.lerpSteps;
            player.x += (player.lerpX - player.x) * inv;
            player.y += (player.lerpY - player.y) * inv;
            player.z += (player.lerpZ - player.z) * inv;
            float yawDelta = player.lerpYaw - player.yaw;
            while (yawDelta > 180.0f) yawDelta -= 360.0f;
            while (yawDelta < -180.0f) yawDelta += 360.0f;
            player.yaw += yawDelta * static_cast<float>(inv);
            player.pitch += (player.lerpPitch - player.pitch) * static_cast<float>(inv);
            --player.lerpSteps;
        }
        // Java LivingEntity head-yaw lerp (updateTrackedHeadRotation):
        // headYaw += wrapDegrees(target - headYaw) / steps each tick.
        if (player.headYawSteps > 0) {
            float headDelta = player.lerpHeadYaw - player.headYaw;
            while (headDelta > 180.0f) headDelta -= 360.0f;
            while (headDelta < -180.0f) headDelta += 360.0f;
            player.headYaw += headDelta / player.headYawSteps;
            if (--player.headYawSteps <= 0) player.headYaw = player.lerpHeadYaw;
        }
        // Java LivingEntity.updateLimbs: horizontal distance this tick * 4,
        // clamped to 1, smoothed into limbDistance; limbAngle accumulates it.
        const double dx = player.x - player.limbPrevX;
        const double dz = player.z - player.limbPrevZ;
        player.limbPrevX = player.x;
        player.limbPrevZ = player.z;
        const float g = std::min(1.0f, static_cast<float>(std::sqrt(dx * dx + dz * dz)) * 4.0f);
        player.limbDistance += (g - player.limbDistance) * 0.4f;
        player.limbAngle += player.limbDistance;
    }
}

void InGameScreen::applyEquipmentUpdates() {
    std::deque<ChunkLoadQueue::EquipmentUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->equipmentUpdates);
    }
    for (const auto& update : updates) {
        if (update.slot < 0 || update.slot > 5) continue;
        const auto it = remotePlayers_.find(update.entityId);
        if (it == remotePlayers_.end()) {
            // Equipment can beat the spawn packet — buffer like Java's
            // entity tracker does.
            pendingEquipment_[update.entityId][update.slot] =
                {update.itemId, update.tintColor};
            continue;
        }
        RemotePlayer& player = it->second;
        player.equipment[update.slot] = {update.itemId, update.tintColor};
        if (update.slot >= 2 && update.slot <= 5) {
            player.armor[update.slot - 2] =
                resolveArmorPiece(update.itemId, update.slot, update.tintColor);
        }
    }
}

std::string InGameScreen::requestSkinTexture(const std::string& url, const std::string& uuidHex) {
    if (url.empty() || uuidHex.size() != 32) return {};
    // The URL comes from the server and is embedded in a shell command —
    // whitelist safe characters only (single-quoted args below).
    static const std::string_view safeChars = "-._~:/?#@!$&*+,;=%";
    for (const char c : url) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || safeChars.find(c) != std::string_view::npos;
        if (!ok) return {};
    }
    const std::filesystem::path dir = std::filesystem::current_path() / "minecraft" / "skins";
    const std::filesystem::path file = dir / (uuidHex + ".png");
    std::error_code ec;
    if (std::filesystem::exists(file, ec) && std::filesystem::file_size(file, ec) > 64) {
        return file.string();
    }
    {
        std::lock_guard<std::mutex> lock(skinMutex_);
        if (skinFailed_.count(uuidHex) || !skinDownloadsInFlight_.insert(uuidHex).second) {
            return {};
        }
    }
    std::filesystem::create_directories(dir, ec);
    const std::string path = file.string();
    const std::string cmd =
        "curl -sfL --max-time 20 -o '" + path + "' '" + url + "'";
    std::thread([this, uuidHex, cmd]() {
        const int rc = std::system(cmd.c_str());
        {
            std::lock_guard<std::mutex> lock(skinMutex_);
            skinDownloadsInFlight_.erase(uuidHex);
            if (rc != 0) skinFailed_.insert(uuidHex);
        }
    }).detach();
    return {};
}

void InGameScreen::applyInventorySlotUpdates() {
    std::deque<ChunkLoadQueue::InventorySlotUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->inventorySlotUpdates);
    }
    if (!playerInventory_) return;
    for (const auto& update : updates) {
        if (update.slot >= 0 && update.slot < inventory::PlayerInventory::SLOT_COUNT) {
            playerInventory_->setSlotByIndex(update.slot, update.stack);
        }
    }
}

void InGameScreen::applyHeldItemUpdate() {
    std::optional<int> slot;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        slot.swap(chunkLoadQueue_->heldItemSlot);
    }
    if (!slot || !playerInventory_) return;
    if (*slot >= 0 && *slot < inventory::PlayerInventory::HOTBAR_SIZE) {
        playerInventory_->setSelectedSlot(*slot);
    }
}

void InGameScreen::applyDroppedItemSpawnUpdates() {
    std::deque<ChunkLoadQueue::DroppedItemSpawnUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->droppedItemSpawns);
        for (auto it = chunkLoadQueue_->heldDroppedItemSpawns.begin();
             it != chunkLoadQueue_->heldDroppedItemSpawns.end();) {
            if (it->dimension == dimension_) {
                updates.push_back(*it);
                it = chunkLoadQueue_->heldDroppedItemSpawns.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const auto& update : updates) {
        if (update.dimension != dimension_) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            if (chunkLoadQueue_->heldDroppedItemSpawns.size() < 512)
                chunkLoadQueue_->heldDroppedItemSpawns.push_back(update);
            continue;
        }
        const auto existing = std::find_if(droppedItems_.begin(), droppedItems_.end(),
            [&](const auto& item) { return item && item->getId() == update.entityId; });
        if (existing != droppedItems_.end()) {
            (*existing)->setCount(update.count);
            (*existing)->setPosition(update.x, update.y, update.z);
        } else {
            auto item = std::make_shared<entity::ItemEntity>(
                update.entityId, update.itemId, update.count,
                update.x, update.y, update.z);
            droppedItems_.push_back(std::move(item));
        }
    }
}

void InGameScreen::applyOpenChestUpdates() {
    std::deque<ChunkLoadQueue::OpenChestUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->openChestUpdates);
    }
    for (const auto& update : updates) openChestScreen(update);
}

void InGameScreen::applyOpenCraftingUpdates() {
    std::deque<ChunkLoadQueue::OpenCraftingUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->openCraftingUpdates);
    }
    for (const auto& update : updates) openCraftingScreen(update);
}

void InGameScreen::applyCraftingResultUpdates() {
    std::deque<ChunkLoadQueue::CraftingResultUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->craftingResultUpdates);
    }
    auto screen = craftingScreen_.lock();
    if (!screen) return;
    for (const auto& update : updates) screen->setResult(update.result);
}

void InGameScreen::applyCraftingCursorUpdates() {
    std::deque<ChunkLoadQueue::CraftingCursorUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->craftingCursorUpdates);
    }
    auto screen = craftingScreen_.lock();
    if (!screen) return;
    for (const auto& update : updates) screen->setCarried(update.carried);
}

void InGameScreen::openChestScreen(const ChunkLoadQueue::OpenChestUpdate& update) {
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    const bool remoteJava = integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol();
    containerSyncId_ = remoteJava ? update.syncId : -1;
    containerTransactionId_ = 0;

    auto onClose = [this, self]() {
        if (integratedClient_)
            integratedClient_->getNetworkHandler()->sendPacket(
                std::make_shared<network::packet::c2s::play::CloseContainerC2SPacket>());
        chestScreen_.reset();
        containerSyncId_ = -1;
        openScreen_(self);
    };

    if (remoteJava) {
        // Java protocol: clicks are sent as ClickWindow transactions; the
        // screen still predicts locally and the server corrects via
        // ContainerSlotUpdate/Inventory syncs.
        auto onSlotClick = [this](int windowSlot, int button, int actionType,
                                  const inventory::ItemStack& carried) {
            if (!integratedClient_ || windowSlot < 0) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::ClickWindowC2SPacket>();
            packet->syncId = containerSyncId_ >= 0 ? containerSyncId_ : 0;
            packet->slot = windowSlot;
            packet->button = button;
            packet->actionType = static_cast<
                network::packet::c2s::play::ClickWindowC2SPacket::ActionType>(actionType);
            packet->transactionId = ++containerTransactionId_;
            // Java ClickWindowC2SPacket carries the cursor (carried) stack.
            packet->stack = carried;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
        auto screen = std::make_shared<Client::Gui::Screens::InGame::ChestScreen>(
            update.title.empty() ? "Chest" : update.title,
            playerInventory_, update.items,
            [](int, const inventory::ItemStack&) {}, onClose,
            update.containerSlots, onSlotClick);
        chestScreen_ = screen;
        openScreen_(screen);
        return;
    }

    chestScreen_.reset();
    // Chest window indices: 0-26 chest slots -> SetChestSlotC2SPacket;
    // 27-53 player storage / 54-62 hotbar -> unified player index ->
    // SetInventorySlotC2SPacket (same as the inventory screen).
    auto onSlotChanged = [this](int slot, const inventory::ItemStack& stack) {
        if (slot < 27) {
            auto packet = std::make_shared<
                network::packet::c2s::play::SetChestSlotC2SPacket>();
            packet->slot = slot;
            packet->stack = stack;
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(packet);
            return;
        }
        const int unified = slot < 54 ? 9 + (slot - 27) : slot - 54;
        auto packet = std::make_shared<
            network::packet::c2s::play::SetInventorySlotC2SPacket>();
        packet->slot = unified;
        packet->stack = stack;
        if (integratedClient_)
            integratedClient_->getNetworkHandler()->sendPacket(packet);
    };

    openScreen_(std::make_shared<Client::Gui::Screens::InGame::ChestScreen>(
        "Chest", playerInventory_, update.items, onSlotChanged, onClose));
}

void InGameScreen::applyContainerInventoryUpdates() {
    std::deque<ChunkLoadQueue::ContainerInventoryUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->containerInventoryUpdates);
    }
    auto screen = chestScreen_.lock();
    if (!screen) return;
    for (const auto& update : updates) {
        if (update.syncId != containerSyncId_) continue;
        for (const auto& entry : update.slots) {
            if (entry.first >= 0 && entry.first < screen->containerSlots() + 36) {
                screen->setWindowStack(entry.first, entry.second);
            }
        }
    }
}

void InGameScreen::applyContainerSlotUpdates() {
    std::deque<ChunkLoadQueue::ContainerSlotUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->containerSlotUpdates);
    }
    auto screen = chestScreen_.lock();
    if (!screen) return;
    for (const auto& update : updates) {
        if (update.windowSlot >= 0 && update.windowSlot < screen->containerSlots() + 36) {
            screen->setWindowStack(update.windowSlot, update.stack);
        }
    }
}

void InGameScreen::applyContainerCloseUpdates() {
    std::deque<int> syncIds;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        syncIds.swap(chunkLoadQueue_->containerCloseSyncIds);
    }
    if (syncIds.empty()) return;
    auto screen = chestScreen_.lock();
    if (!screen) return;
    if (containerSyncId_ >= 0 && syncIds.back() != containerSyncId_) return;
    chestScreen_.reset();
    containerSyncId_ = -1;
    if (openScreen_) openScreen_(shared_from_this());
}

void InGameScreen::openCraftingScreen(const ChunkLoadQueue::OpenCraftingUpdate& update) {
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    const bool remoteJava = integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol();
    // Java protocol: every slot interaction is a ClickWindow transaction —
    // the private SetCraftingSlot/SetInventorySlot/CraftResult packets must
    // not fire (SetInventorySlot would encode as CreativeInventoryAction,
    // which survival servers reject).
    auto onSlotChanged = remoteJava
        ? Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotChangedCallback(
              [](int, const inventory::ItemStack&) {})
        : Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotChangedCallback(
              [this](int slot, const inventory::ItemStack& stack) {
        if (slot >= 1 && slot <= 9) {
            auto packet = std::make_shared<
                network::packet::c2s::play::SetCraftingSlotC2SPacket>();
            packet->slot = slot - 1;
            packet->stack = stack;
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(packet);
            return;
        }
        const int unified = slot < 37 ? 9 + (slot - 10) : slot - 37;
        auto packet = std::make_shared<
            network::packet::c2s::play::SetInventorySlotC2SPacket>();
        packet->slot = unified;
        packet->stack = stack;
        if (integratedClient_)
            integratedClient_->getNetworkHandler()->sendPacket(packet);
              });
    auto onCraft = remoteJava
        ? Client::Gui::Screens::InGame::CraftingScreen::CraftCallback(
              [](const inventory::ItemStack&) {})
        : Client::Gui::Screens::InGame::CraftingScreen::CraftCallback(
              [this](const inventory::ItemStack& carried) {
        auto packet = std::make_shared<
            network::packet::c2s::play::CraftResultC2SPacket>();
        packet->carried = carried;
        if (integratedClient_)
            integratedClient_->getNetworkHandler()->sendPacket(packet);
              });
    // Java returns the carried stack to the inventory on container close.
    auto onCloseCursor = remoteJava
        ? Client::Gui::Screens::InGame::CraftingScreen::CloseCursorCallback(
              [](const inventory::ItemStack&) {})
        : Client::Gui::Screens::InGame::CraftingScreen::CloseCursorCallback(
              [this](const inventory::ItemStack& carried) {
        if (carried.isEmpty() || !playerInventory_) return;
        inventory::ItemStack remaining = carried;
        for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                            !remaining.isEmpty(); ++i) {
            auto& slot = playerInventory_->main[i];
            if (!slot.isEmpty() && slot.item == remaining.item &&
                slot.count < slot.getMaxCount()) {
                const int moved = std::min(slot.getMaxCount() - slot.count,
                                           remaining.count);
                slot.count += moved;
                remaining.count -= moved;
            }
        }
        for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                            !remaining.isEmpty(); ++i) {
            auto& slot = playerInventory_->main[i];
            if (!slot.isEmpty()) continue;
            const int moved = std::min(remaining.count, slot.getMaxCount());
            slot = inventory::ItemStack(remaining.item, moved,
                                        remaining.damage);
            remaining.count -= moved;
        }
        // Sync every main-inventory slot to the server (only MAIN_SIZE can
        // have changed; armor/offhand are untouched by crafting).
        for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE; ++i) {
            auto sync = std::make_shared<
                network::packet::c2s::play::SetInventorySlotC2SPacket>();
            sync->slot = i;
            sync->stack = playerInventory_->main[i];
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(sync);
        }
              });
    auto onClose = [this, self]() {
        auto packet = std::make_shared<
            network::packet::c2s::play::CloseContainerC2SPacket>();
        if (integratedClient_)
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        openScreen_(self);
    };

    // Java protocol: crafting-table clicks are ClickWindow on the table's
    // sync id (slot indices already match the Java window layout).
    Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback onCraftClick;
    if (integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol()) {
        onCraftClick = [this](int windowSlot, int button, int actionType,
                              const inventory::ItemStack& carried) {
            if (!integratedClient_ || windowSlot < 0) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::ClickWindowC2SPacket>();
            packet->syncId = containerSyncId_ >= 0 ? containerSyncId_ : 0;
            packet->slot = windowSlot;
            packet->button = button;
            packet->actionType = static_cast<
                network::packet::c2s::play::ClickWindowC2SPacket::ActionType>(actionType);
            packet->transactionId = ++containerTransactionId_;
            packet->stack = carried;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
    }
    auto screen = std::make_shared<Client::Gui::Screens::InGame::CraftingScreen>(
        "Crafting", playerInventory_, update.grid, update.result,
        onSlotChanged, onCraft, onCloseCursor, onClose, onCraftClick);
    craftingScreen_ = screen;
    openScreen_(screen);
}

void InGameScreen::applyBossBarUpdates() {
    if (!inGameHud_) return;
    std::deque<ChunkLoadQueue::BossBarUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->bossBarUpdates);
    }
    for (const auto& update : updates) {
        inGameHud_->applyBossBar(update.uuid, update.action, update.title,
                                 update.health, update.color, update.style);
    }
}

void InGameScreen::applyDimensionChange() {
    std::optional<int> pending;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        pending.swap(chunkLoadQueue_->pendingDimension);
    }
    if (!pending || *pending == dimension_) return;
    const int oldDimension = dimension_;
    dimension_ = *pending;

    // Java ClientPlayerEntity.onDimensionChanged: the client drops its
    // world, entities and chunk state, then the server streams the new
    // dimension's chunks around the (already teleported) player.
    passiveAnimals_.clear();
    droppedItems_.clear();
    spawnedAnimalChunks_.clear();
    animalNetTargets_.clear();
    serverSpawnedAnimalIds_.clear();
    receivedEntityPositions_ = false;
    receivedEntitySpawns_ = false;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        // Chunk packets for the NEW dimension can already be queued — the
        // server starts streaming the moment it sends this packet, and the
        // bridge delivers them before this tick runs. Keep them (they are
        // applied right after the snapshot is rebuilt); only drop chunks
        // streamed for the old dimension.
        const int newDimension = *pending;
        auto& queuedChunks = chunkLoadQueue_->chunks;
        const auto queuedBefore = queuedChunks.size();
        queuedChunks.erase(std::remove_if(queuedChunks.begin(), queuedChunks.end(),
            [newDimension](const LoadedChunk& chunk) { return chunk.dimension != newDimension; }),
            queuedChunks.end());
        if (chunkTraceEnabled() && queuedChunks.size() != queuedBefore) {
            ::util::Logger::debug("ChunkNet",
                "DIMCHANGE " + std::to_string(oldDimension) + "->" +
                std::to_string(newDimension) + ": dropped " +
                std::to_string(queuedBefore - queuedChunks.size()) +
                " old-dimension queued chunk(s), kept " +
                std::to_string(queuedChunks.size()));
        }
        auto& heldChunks = chunkLoadQueue_->heldChunks;
        const auto heldBefore = heldChunks.size();
        heldChunks.erase(std::remove_if(heldChunks.begin(), heldChunks.end(),
            [newDimension](const LoadedChunk& chunk) { return chunk.dimension != newDimension; }),
            heldChunks.end());
        if (chunkTraceEnabled() && heldChunks.size() != heldBefore) {
            ::util::Logger::debug("ChunkNet",
                "DIMCHANGE also purged " +
                std::to_string(heldBefore - heldChunks.size()) +
                " held old-dimension chunk(s)");
        }
        auto& queuedBlockUpdates = chunkLoadQueue_->blockUpdates;
        queuedBlockUpdates.erase(std::remove_if(queuedBlockUpdates.begin(), queuedBlockUpdates.end(),
            [newDimension](const ChunkLoadQueue::BlockUpdate& update) { return update.dimension != newDimension; }),
            queuedBlockUpdates.end());
        chunkLoadQueue_->entitySpawnUpdates.clear();
        chunkLoadQueue_->entityPositionUpdates.clear();
        chunkLoadQueue_->entityDamageUpdates.clear();
        chunkLoadQueue_->entityDespawnIds.clear();
        chunkLoadQueue_->droppedItemSpawns.clear();
        // Held spawns for the OLD dimension are stale (the server resends
        // the new dimension's entities via resendEntitiesForDimension);
        // keep only ones targeting the dimension we just entered.
        auto& heldSpawns = chunkLoadQueue_->heldEntitySpawns;
        heldSpawns.erase(std::remove_if(heldSpawns.begin(), heldSpawns.end(),
            [newDimension](const ChunkLoadQueue::EntitySpawnUpdate& u) {
                return u.dimension != newDimension; }), heldSpawns.end());
        auto& heldItems = chunkLoadQueue_->heldDroppedItemSpawns;
        heldItems.erase(std::remove_if(heldItems.begin(), heldItems.end(),
            [newDimension](const ChunkLoadQueue::DroppedItemSpawnUpdate& u) {
                return u.dimension != newDimension; }), heldItems.end());
    }

    // Replace the snapshot with an empty one centred on the player so
    // maybeRechunk() re-requests the destination dimension's terrain.
    auto empty = std::make_shared<network::WorldSnapshot>();
    empty->minY = 0;
    empty->width = 16;
    empty->depth = 16;
    empty->height = 256;
    empty->blocks.assign(16u * 16u * 256u, 0);
    empty->biomes.assign(16u * 16u, 0);
    empty->loadedChunks.assign(1, 0);
    empty->revision = nextRevision_++;
    snapshot_ = std::move(empty);
    if (clientWorld_) clientWorld_->setSnapshot(snapshot_);
    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    snapshotCentreX_ = centerChunkX * 16;
    snapshotCentreZ_ = centerChunkZ * 16;
    pendingCenterChunkX_ = centerChunkX;
    pendingCenterChunkZ_ = centerChunkZ;
    // Leave expandedSnapshotPrepared_ false so maybeRechunk() builds the
    // FULL view-distance snapshot before applyLoadedChunks accepts any
    // chunk. Marking it prepared here used to leave a 16x16 stub in place:
    // every streamed chunk outside the center cell was discarded by the
    // bounds check, and since the server never resends "sent" chunks the
    // destination dimension kept permanent holes until rejoin.
    expandedSnapshotPrepared_ = false;
    initialMeshSubmitted_ = true;
    viewDistanceChanged_ = true;
    // Every baked chunk mesh belongs to the old dimension — drop them now
    // rather than letting foreign terrain render until the next isChunkLoaded
    // sweep catches up.
    if (gameRenderer_) gameRenderer_->refreshAllChunks();
}

bool InGameScreen::isPlayerDead() const {
    // Java DeathScreen: shown when a survival/adventure player's health hits 0.
    return (gameMode_ == "survival" || gameMode_ == "adventure") && playerHealth_ <= 0.0f;
}

void InGameScreen::unloadChunksOutsideViewDistance() {
    // The client never deletes received chunk data. The server only resends
    // chunks that leave its needed-set, so wiping blocks here for chunks that
    // are still "sent" server-side (its request centre lags the player, worst
    // when moving fast) left permanent holes. Out-of-view chunks simply stop
    // being rendered; the snapshot grid already bounds how much is held, and
    // prepareSnapshot drops anything outside the next view circle — which the
    // server then treats as unsent and streams again.
    if (!snapshot_) return;

    const int centerChunkX = static_cast<int>(std::floor(player_.getX() / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(player_.getZ() / 16.0));
    const int watchDistance = world::ChunkDistance::getServerWatchDistance(clientViewDistance_);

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
}

void InGameScreen::renderWorld() {
    if (gameRenderer_ && snapshot_) {
        // Calculate camera position based on perspective
        double camX = player_.getX();
        double camY = player_.getY();
        double camZ = player_.getZ();
        float camYaw = player_.getYaw();
        float camPitch = player_.getPitch();
        const auto target = raycastBlock(kBlockReach);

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

        // Only draw entities whose chunk blocks have actually arrived —
        // spawn packets routinely beat chunk data during streaming.
        renderableAnimals_.clear();
        renderableAnimals_.reserve(passiveAnimals_.size());
        for (const auto& animal : passiveAnimals_) {
            if (animal && !animal->isDead() &&
                isEntityChunkReady(animal->getX(), animal->getZ()))
                renderableAnimals_.push_back(animal);
        }
        renderableItems_.clear();
        renderableItems_.reserve(droppedItems_.size());
        for (const auto& item : droppedItems_) {
            if (item && isEntityChunkReady(item->getX(), item->getZ()))
                renderableItems_.push_back(item);
        }
        renderableRemotePlayers_.clear();
        renderableRemotePlayers_.reserve(remotePlayers_.size());
        for (auto& [id, remote] : remotePlayers_) {
            (void)id;
            if (remote.dimension != dimension_ ||
                !isEntityChunkReady(remote.x, remote.z)) continue;
            // Late-arriving PlayerList entries still resolve here — the
            // player list can beat or trail the spawn packet.
            if (remote.uuidHex.size() == 32) {
                if (const auto it = playerList_.find(remote.uuidHex);
                    it != playerList_.end()) {
                    if (remote.name.empty() && !it->second.name.empty()) {
                        remote.name = it->second.name;
                    }
                    if (remote.skinTexture.empty() && !it->second.skinUrl.empty()) {
                        remote.skinTexture =
                            requestSkinTexture(it->second.skinUrl, remote.uuidHex);
                    }
                }
            }
            renderableRemotePlayers_.push_back(
                {remote.x, remote.y, remote.z, remote.yaw, remote.pitch, remote.headYaw,
                 false, remote.limbAngle, remote.limbDistance,
                 remote.name, remote.skinTexture, remote.armor,
                 remote.equipment[0].itemId, remote.equipment[1].itemId});
        }
        gameRenderer_->render(snapshot_, width_, height_,
                      camX, camY, camZ, camYaw, camPitch,
                      static_cast<float>(gameOptions_.fov),
                      player_.getStandingEyeHeight(),
                      player_.getX(), player_.getY(), player_.getZ(), player_.getYaw(),
                      player_.getLimbAngle(), player_.getLimbDistance(),
                      cameraPerspective_ != 0 && gameMode_ != "spectator",
                      player_.isSneaking(),
                      cameraPerspective_ == 0 && gameMode_ != "spectator",
                      playerInventory_ && !playerInventory_->getMainHandStack().isEmpty()
                          ? playerInventory_->getMainHandStack().item : 0,
                      playerInventory_ && !playerInventory_->offHand[0].isEmpty()
                          ? playerInventory_->offHand[0].item : 0,
                      swingTicks_ > 0
                          ? 1.0f - static_cast<float>(swingTicks_) / 8.0f
                          : 0.0f,
                      renderableAnimals_, renderableItems_, renderableRemotePlayers_,
                      target.has_value(), target ? target->pos.getX() : 0,
                      target ? target->pos.getY() : 0, target ? target->pos.getZ() : 0,
                      miningHeld_ && miningPosition_.has_value() && miningProgress_ > 0.0,
                      miningPosition_ ? miningPosition_->getX() : 0,
                      miningPosition_ ? miningPosition_->getY() : 0,
                      miningPosition_ ? miningPosition_->getZ() : 0,
                      std::clamp(static_cast<int>(miningProgress_ * 10.0), 0, 9),
                      showEntityHitboxes_);
        // Same matrix WorldRenderer used — kept for nametag projection.
        lastViewProjection_ = Render::Camera::makeViewProjection(
            static_cast<float>(width_) / static_cast<float>(height_),
            camX, camY + player_.getStandingEyeHeight(), camZ,
            camYaw, camPitch, static_cast<float>(gameOptions_.fov));
        hasViewProjection_ = true;
        initialMeshSubmitted_ = true;
    }
}

void InGameScreen::updateWorldIcon() {
    // Port of Java GameRenderer.updateWorldIcon: while in a singleplayer world
    // with no icon.png yet, capture the framebuffer once terrain is ready.
    // Runs at most once per second like Java's lastWorldIconUpdate gate.
    if (worldIconPath_.empty() || worldIconPresent_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastWorldIconUpdate_ < std::chrono::milliseconds(1000)) return;
    lastWorldIconUpdate_ = now;

    // Java: hasIconFile() — stop once icon.png exists (and never regenerate).
    worldIconPresent_ = std::filesystem::is_regular_file(worldIconPath_);
    if (worldIconPresent_) return;

    if (!snapshot_) return;
    // Java: getCompletedChunkCount() > 10 — count the snapshot's loaded chunks.
    int loadedChunks = 0;
    for (const std::uint8_t loaded : snapshot_->loadedChunks) {
        if (loaded) ++loadedChunks;
    }
    if (loadedChunks <= 10) return;
    // Java: isTerrainRenderComplete() — no mesh build still in flight.
    if (gameRenderer_ && gameRenderer_->isMeshPending()) return;

    if (gameRenderer_ && gameRenderer_->captureWorldIcon(worldIconPath_)) {
        ::util::Logger::info("World", "Saved world icon to " + worldIconPath_.string());
    }
}

void InGameScreen::render(const DrawContext& context, double /*mouseX*/, double /*mouseY*/) {
    // Render the 3-D world
    renderWorld();
    updateWorldIcon();

    // Nametags above remote players (Java renders the profile name over
    // the head within ~64 blocks). Screen-space text projected through the
    // same view-projection matrix the world pass used.
    if (context.text && hasViewProjection_) {
        const auto& m = lastViewProjection_;
        for (const auto& remote : renderableRemotePlayers_) {
            if (remote.name.empty()) continue;
            const double dx = remote.x - player_.getX();
            const double dy = remote.y - player_.getY();
            const double dz = remote.z - player_.getZ();
            if (dx * dx + dy * dy + dz * dz > 64.0 * 64.0) continue;
            const double px = remote.x;
            const double py = remote.y + 2.3; // above the 1.8-block model
            const double pz = remote.z;
            const double cx = m[0] * px + m[4] * py + m[8] * pz + m[12];
            const double cy = m[1] * px + m[5] * py + m[9] * pz + m[13];
            const double cw = m[3] * px + m[7] * py + m[11] * pz + m[15];
            if (cw <= 0.01) continue; // behind the camera
            const double ndcX = cx / cw;
            const double ndcY = cy / cw;
            const int sx = static_cast<int>((ndcX + 1.0) * 0.5 * width_);
            const int sy = static_cast<int>((1.0 - ndcY) * 0.5 * height_);
            // Java renders nametags at a constant screen size; scale with
            // distance instead so the tag grows as you walk up to the player.
            const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const int scale = std::clamp(
                static_cast<int>(std::lround(14.0 / std::max(dist, 0.5))), 1, 4);
            const int textW = context.textWidth
                ? context.textWidth(remote.name, scale) : 0;
            // Dark translucent plate behind the text (Java's 0x40000000 bg).
            if (context.fill) {
                context.fill(sx - textW / 2 - scale, sy - scale,
                             textW + 2 * scale, 9 * scale, 0x40000000u);
            }
            context.text(remote.name, sx, sy, 0xffffffffu, true, scale);
        }
    }

    // --- HUD ---
    if (context.fill) {
        const int cx = width_  / 2;
        const int cy = height_ / 2;
        // Crosshair
        context.fill(cx - 5, cy - 1, 10, 2, 0xffffffff);
        context.fill(cx - 1, cy - 5,  2, 10, 0xffffffff);
    }

    // Java InGameHud.renderPortalOverlay: the portal sprite stretched over
    // the whole screen, alpha = f^4 * 0.8 + 0.2 (f = nausea strength).
    // The texture is a 16x512 strip — 32 frames animated at ~20 fps.
    if (portalNausea_ > 0.0f && context.image) {
        float f = portalNausea_;
        float alpha;
        if (f < 1.0f) {
            f *= f;
            f *= f;
            alpha = f * 0.8f + 0.2f;
        } else {
            alpha = 1.0f;
        }
        const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        const int frame = static_cast<int>(nowMs / 50) % 32;
        const unsigned int tint =
            (static_cast<unsigned int>(alpha * 255.0f) << 24) | 0x00ffffffu;
        context.image("minecraft/textures/block/nether_portal.png",
                      0, 0, width_, height_,
                      0, frame * 16, 16, 16, 16, 512, tint);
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
    if (isPlayerDead()) return true; // Java DeathScreen captures all input
    if (key == GLFW_KEY_ESCAPE) {
        openPauseMenu();
        return true;
    }
    if (key == GLFW_KEY_E) {
        openInventoryScreen();
        return true;
    }
    if (key == GLFW_KEY_T || key == GLFW_KEY_SLASH) {
        openChatScreen(key == GLFW_KEY_SLASH);
        return true;
    }
    if (key == GLFW_KEY_F) {
        // Swap main-hand and off-hand stacks (like Minecraft's offhand swap)
        if (gameMode_ == "spectator" || !playerInventory_) return true;
        inventory::ItemStack mainStack = playerInventory_->getMainHandStack();
        inventory::ItemStack offStack = playerInventory_->offHand[0];
        playerInventory_->offHand[0] = mainStack;
        playerInventory_->setStack(playerInventory_->getSelectedSlot(), offStack);
        return true;
    }
    if (key == GLFW_KEY_F5) {
        // Cycle camera perspective: 0=first, 1=third-back, 2=third-front
        cameraPerspective_ = (cameraPerspective_ + 1) % 3;
        return true;
    }
    // F3+B (Java debug hitboxes): toggle entity bounding-box rendering.
    if (key == GLFW_KEY_B && window_.isKeyDown(GLFW_KEY_F3)) {
        showEntityHitboxes_ = !showEntityHitboxes_;
        return true;
    }
    // "]" or F3+A: rebuild every chunk mesh client-side. Useful for chasing
    // stale/missing chunk geometry; touches no world data.
    if (key == GLFW_KEY_RIGHT_BRACKET ||
        (key == GLFW_KEY_A && window_.isKeyDown(GLFW_KEY_F3))) {
        if (gameRenderer_) gameRenderer_->refreshAllChunks();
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

bool InGameScreen::tryAttackRemotePlayer() {
    constexpr double reach = kBlockReach;
    const Math::Box bounds = player_.getBoundingBox();
    const double eyeX = (bounds.x1 + bounds.x2) * 0.5;
    const double eyeY = bounds.y1 + player_.getStandingEyeHeight();
    const double eyeZ = (bounds.z1 + bounds.z2) * 0.5;
    const double yawRad = player_.getYaw() * (M_PI / 180.0);
    const double pitchRad = player_.getPitch() * (M_PI / 180.0);
    const double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    const double dirY = -std::sin(pitchRad);
    const double dirZ = std::cos(yawRad) * std::cos(pitchRad);

    int bestId = -1;
    double bestT = reach;
    for (const auto& [id, remote] : remotePlayers_) {
        if (remote.dimension != dimension_) continue;
        // Player capsule approximated as a sphere at chest height.
        const double cx = remote.x - eyeX;
        const double cy = (remote.y + 0.9) - eyeY;
        const double cz = remote.z - eyeZ;
        const double t = cx * dirX + cy * dirY + cz * dirZ;
        if (t < 0.0 || t > bestT) continue;
        const double px = cx - dirX * t;
        const double py = cy - dirY * t;
        const double pz = cz - dirZ * t;
        if (px * px + py * py + pz * pz > 0.9 * 0.9) continue;
        bestT = t;
        bestId = id;
    }
    if (bestId < 0) return false;
    sendHandSwing(0);
    auto attack = std::make_shared<network::packet::c2s::play::PlayerInteractEntityC2SPacket>();
    attack->entityId = bestId;
    attack->type = network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType::ATTACK;
    integratedClient_->getNetworkHandler()->sendPacket(attack);
    return true;
}

bool InGameScreen::tryAttackAnimal() {
    constexpr double attackReach = kBlockReach;
    const auto animalHit = raycastAnimal(attackReach);
    if (!animalHit) return false;
    const auto hit = raycastBlock(attackReach);
    double blockDistance = std::numeric_limits<double>::infinity();
    if (hit) {
        const Math::Box playerBounds = player_.getBoundingBox();
        const double eyeX = (playerBounds.x1 + playerBounds.x2) * 0.5;
        const double eyeY = playerBounds.y1 + player_.getStandingEyeHeight();
        const double eyeZ = (playerBounds.z1 + playerBounds.z2) * 0.5;
        const double dx = (hit->pos.getX() + hit->hitX) - eyeX;
        const double dy = (hit->pos.getY() + hit->hitY) - eyeY;
        const double dz = (hit->pos.getZ() + hit->hitZ) - eyeZ;
        blockDistance = std::sqrt(dx * dx + dy * dy + dz * dz);
    }
    if (animalHit->distance > blockDistance) return false;
    ::util::Logger::info("Combat", "Attack raycast hit entity " + std::to_string(animalHit->animal->getId()) +
                         " dist=" + std::to_string(animalHit->distance));
    sendHandSwing(0);
    auto attack = std::make_shared<network::packet::c2s::play::PlayerInteractEntityC2SPacket>();
    attack->entityId = animalHit->animal->getId();
    attack->type = network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType::ATTACK;
    integratedClient_->getNetworkHandler()->sendPacket(attack);
    return true;
}

bool InGameScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (gameMode_ == "spectator") return true;
    // Button 0 = left click (break block)
    // Button 1 = right click (place block)
    if (button == 0) {
        swingTicks_ = 8;
        attackRepeatProgress_ = 0.0;
        if (tryAttackRemotePlayer()) return true;
        if (tryAttackAnimal()) return true;
        if (gameMode_ == "adventure") return true;
        const auto hit = raycastBlock(kBlockReach);
        if (hit && snapshot_) {
            // Nether portal cells are unbreakable by hand (Java: they only
            // pop when the obsidian frame breaks) — don't mine or predict.
            const int lx = hit->pos.getX() - snapshot_->originX;
            const int lz = hit->pos.getZ() - snapshot_->originZ;
            if (lx >= 0 && lz >= 0 && lx < snapshot_->width && lz < snapshot_->depth &&
                hit->pos.getY() >= snapshot_->minY &&
                hit->pos.getY() < snapshot_->minY + snapshot_->height &&
                block::Blocks::fromRawId(
                    snapshot_->getBlock(lx, hit->pos.getY(), lz)).name ==
                    "minecraft:nether_portal") {
                return true;
            }
        }
        if (hit) {
            miningHeld_ = true;
            miningPosition_ = hit->pos;
            miningSide_ = hit->side;
            miningProgress_ = 0.0;
            sendHandSwing(0);
            sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::START_DESTROY_BLOCK,
                            hit->pos, hit->side);
            if (gameMode_ == "creative") {
                sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
                                hit->pos, hit->side);
                predictBlock(hit->pos.getX(), hit->pos.getY(), hit->pos.getZ(), 0);
                miningHeld_ = false;
                miningPosition_.reset();
                miningProgress_ = 0.0;
            }
        }
        return true;
    } else if (button == 1) {
        // Adventure blocks breaking/placing but still allows item use and
        // container interaction, so right-click packets must still be sent.
        const auto hit = raycastBlock(kBlockReach);
        if (snapshot_ && playerInventory_) {
            const int selectedSlot = playerInventory_->getSelectedSlot();
            inventory::ItemStack stack = playerInventory_->getStack(selectedSlot);
            // Java's getActiveHand(): main hand wins, off-hand is used when
            // the main hand is empty — item GUIs must work from either hand.
            const inventory::ItemStack offStack = playerInventory_->getSlotByIndex(
                inventory::PlayerInventory::OFFHAND_INDEX);
            const int useHand = stack.isEmpty() && !offStack.isEmpty() ? 1 : 0;
            // Java ClientPlayerInteractionManager.interactBlock/interactItem
            // calls player.swingHand — other players see the arm swing and
            // anticheats expect the HandSwing packet alongside use packets.
            sendHandSwing(useHand);
            if (hit) {
                // Java's interactBlock: the server runs the item's
                // useOnBlock (and use() on PASS) authoritatively. Sent even
                // with an empty hand — doors, trapdoors, fence gates and
                // chests respond to bare-handed clicks server-side.
                auto packet = std::make_shared<network::packet::c2s::play::PlayerInteractBlockC2CPacket>();
                packet->hand = useHand;
                packet->blockX = hit->pos.getX();
                packet->blockY = hit->pos.getY();
                packet->blockZ = hit->pos.getZ();
                packet->face = static_cast<int>(hit->side);
                packet->hitX = hit->hitX;
                packet->hitY = hit->hitY;
                packet->hitZ = hit->hitZ;
                integratedClient_->getNetworkHandler()->sendPacket(packet);

                // Java's doItemUse: when the targeted block's onUse returns
                // PASS (nearly every non-interactive block), the client also
                // sends UseItem — that's what opens item-driven GUIs like
                // menus, written books and the server selector. Only skip it
                // for blocks that actually consume the interaction.
                if (!stack.isEmpty() || !offStack.isEmpty()) {
                    const int blx = hit->pos.getX() - snapshot_->originX;
                    const int blz = hit->pos.getZ() - snapshot_->originZ;
                    std::string blockName;
                    if (blx >= 0 && blz >= 0 && blx < snapshot_->width &&
                        blz < snapshot_->depth &&
                        hit->pos.getY() >= snapshot_->minY &&
                        hit->pos.getY() < snapshot_->minY + snapshot_->height) {
                        blockName = block::Blocks::fromRawId(
                            snapshot_->getBlock(blx, hit->pos.getY(), blz)).name;
                    }
                    static const std::unordered_set<std::string> interactiveBlocks = {
                        "minecraft:chest", "minecraft:trapped_chest", "minecraft:ender_chest",
                        "minecraft:barrel", "minecraft:furnace", "minecraft:blast_furnace",
                        "minecraft:smoker", "minecraft:hopper", "minecraft:dispenser",
                        "minecraft:dropper", "minecraft:crafting_table",
                        "minecraft:enchanting_table", "minecraft:anvil",
                        "minecraft:grindstone", "minecraft:stonecutter",
                        "minecraft:cartography_table", "minecraft:loom",
                        "minecraft:smithing_table", "minecraft:bed",
                        "minecraft:beacon", "minecraft:brewing_stand",
                        "minecraft:note_block", "minecraft:jukebox",
                        "minecraft:campfire", "minecraft:sweet_berry_bush",
                        "minecraft:cake", "minecraft:composter", "minecraft:daylight_detector",
                        "minecraft:flower_pot", "minecraft:bee_nest", "minecraft:beehive",
                        "minecraft:bell"
                    };
                    const bool isDoorLike = blockName.size() > 14 &&
                        (blockName.find("_door") != std::string::npos ||
                         blockName.find("trapdoor") != std::string::npos ||
                         blockName.find("fence_gate") != std::string::npos ||
                         blockName == "minecraft:button" || blockName == "minecraft:lever" ||
                         blockName == "minecraft:stone_button" || blockName == "minecraft:oak_button" ||
                         blockName.find("_button") != std::string::npos);
                    if (blockName.empty() ||
                        (!interactiveBlocks.count(blockName) && !isDoorLike)) {
                        auto usePacket = std::make_shared<
                            network::packet::c2s::play::PlayerInteractItemC2SPacket>();
                        usePacket->hand = useHand;
                        integratedClient_->getNetworkHandler()->sendPacket(usePacket);
                    }
                }

                if (stack.isEmpty()) return true;
                // Client-side prediction for block placement only; item
                // behaviour (buckets, food) is server-authoritative.
                const Math::BlockPos target = hit->pos.offset(hit->side);
                const int localX = target.getX() - snapshot_->originX;
                const int localZ = target.getZ() - snapshot_->originZ;
                const bool insideSnapshot = localX >= 0 && localZ >= 0 && localX < snapshot_->width &&
                    localZ < snapshot_->depth && target.getY() >= snapshot_->minY &&
                    target.getY() < snapshot_->minY + snapshot_->height;
                const Math::Box placementBounds(target);
                const bool intersectsPlayer = placementBounds.intersects(player_.getBoundingBox());
                const auto placeBlockId = inventory::blockIdForItem(stack.item);
                const std::uint16_t targetId =
                    snapshot_->getBlock(localX, target.getY(), localZ);
                // Java canReplace(): air variants (air/cave_air/void_air)
                // and fluids are replaceable — predict the placement.
                const bool targetAir = block::Blocks::isPlacementReplaceable(targetId);
                if (insideSnapshot && !intersectsPlayer && placeBlockId && targetAir &&
                    gameMode_ != "adventure") {
                    predictBlock(target.getX(), target.getY(), target.getZ(), *placeBlockId);
                    // Creative mode does not consume blocks, like Java.
                    if (gameMode_ != "creative") {
                        if (stack.count > 1) {
                            --stack.count;
                        } else {
                            stack = inventory::ItemStack();
                        }
                        playerInventory_->setStack(selectedSlot, stack);
                    }
                }
            } else if (!hit) {
                // Use in air — eating, emptying buckets, item GUIs (Java's
                // PlayerInteractItemC2SPacket on the active hand).
                auto packet = std::make_shared<network::packet::c2s::play::PlayerInteractItemC2SPacket>();
                packet->hand = useHand;
                integratedClient_->getNetworkHandler()->sendPacket(packet);
            }
        }
        return true;
    }
    return false;
}

bool InGameScreen::mouseScrolled(double amount) {
    if (amount == 0.0) return false;
    if (gameMode_ == "spectator") {
        player_.adjustSpectatorSpeed(amount);
        return true;
    }
    // Java MinecraftClient scroll handling: each full notch cycles the
    // hotbar selection (scroll up = previous slot, wraps around) and the
    // new slot is reported with UpdateSelectedSlotC2SPacket.
    hotbarScrollAccum_ += amount;
    const int steps = static_cast<int>(hotbarScrollAccum_);
    if (steps == 0) return true;
    hotbarScrollAccum_ -= steps;
    if (playerInventory_) {
        constexpr int count = inventory::PlayerInventory::HOTBAR_SIZE;
        int slot = playerInventory_->getSelectedSlot() - steps;
        slot = ((slot % count) + count) % count;
        playerInventory_->setSelectedSlot(slot);
        auto packet = std::make_shared<network::packet::c2s::play::UpdateSelectedSlotC2SPacket>();
        packet->selectedSlot = slot;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    }
    return true;
}

bool InGameScreen::mouseReleased(double, double, int button) {
    if (button == 1) {
        // Java: releasing the use button stops item use (eating/drinking).
        sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action::RELEASE_USE_ITEM,
                        Math::BlockPos(0, 0, 0), Math::Direction::DOWN);
        return true;
    }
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

void InGameScreen::sendHandSwing(int hand) {
    if (!integratedClient_) return;
    auto packet = std::make_shared<network::packet::c2s::play::HandSwingC2SPacket>();
    packet->hand = hand;
    integratedClient_->getNetworkHandler()->sendPacket(packet);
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
    ::util::Logger::info("Dig", "action=" + std::to_string(static_cast<int>(action)) +
                         " pos=(" + std::to_string(pos.getX()) + "," +
                         std::to_string(pos.getY()) + "," + std::to_string(pos.getZ()) +
                         ") side=" + std::to_string(static_cast<int>(side)) +
                         " gameMode=" + gameMode_);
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
        const std::uint16_t hitId = snapshot_->getBlock(localX, blockY, localZ);
        // Fluids have no collision shape in Java — block picking passes
        // through water/lava, so they can never be mined or targeted.
        // Air-family blocks (air/cave_air/void_air) likewise have no
        // outline shape — stronghold interiors are cave_air, so without
        // this check clicks land on invisible cells in front of frames.
        const auto& hitDef = block::Blocks::fromRawId(hitId);
        const bool airFamily = hitDef.name == "minecraft:air" ||
            hitDef.name == "minecraft:cave_air" ||
            hitDef.name == "minecraft:void_air";
        if (hitId != 0 && !hitDef.fluid && !airFamily) {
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

bool InGameScreen::isEntityChunkReady(double x, double z) const {
    if (!snapshot_ || snapshot_->loadedChunks.empty()) return false;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;
    const int chunkX = static_cast<int>(std::floor(x / 16.0)) - snapshot_->originX / 16;
    const int chunkZ = static_cast<int>(std::floor(z / 16.0)) - snapshot_->originZ / 16;
    if (chunkX < 0 || chunkX >= columns || chunkZ < 0 || chunkZ >= rows) return false;
    return snapshot_->loadedChunks[static_cast<std::size_t>(chunkZ) * columns + chunkX] != 0;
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
    // The client predicts animals locally, so it can render "ghost" animals the
    // server never spawned (spawn sets diverge when block states differ). Only
    // animals receiving fresh server position updates are real — attacking a
    // ghost would hit an unknown entity ID server-side and do nothing.
    const bool netFlowing = receivedEntityPositions_;
    const auto now = std::chrono::steady_clock::now();
    for (const auto& animal : passiveAnimals_) {
        if (!animal || animal->isDead()) continue;
        if (!isEntityChunkReady(animal->getX(), animal->getZ())) continue;
        if (netFlowing) {
            const auto target = animalNetTargets_.find(animal->getId());
            if (target == animalNetTargets_.end() ||
                now - target->second.lastUpdate > std::chrono::milliseconds(1000)) {
                continue;
            }
        }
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
    return; // client-side entity generation disabled; server packets only
    // Server spawn packets are authoritative; only self-generate as a fallback
    // for servers that never send them (e.g. dedicated servers without animal sim).
    if (receivedEntitySpawns_) return;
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
    return; // client-side entity generation disabled; server packets only
    // Java: passive animals don't spawn in the Nether.
    if (dimension_ != 0) return;
    const auto spawns = entity::generatePassiveAnimalSpawns(worldSeed_, chunkX, chunkZ, blocks);
    for (const auto& spawn : spawns) {
        const bool exists = std::any_of(passiveAnimals_.begin(), passiveAnimals_.end(), [&](const auto& animal) {
            return animal && animal->getId() == spawn.entityId;
        });
        if (exists) continue;
        auto animal = std::make_shared<entity::PassiveAnimalEntity>(
            spawn.typeId, spawn.entityId, spawn.x, spawn.y, spawn.z);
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

void InGameScreen::openInventoryScreen() {
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    const bool remoteJava = integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol();
    // Java mode: slot writes go through ClickWindow only — the private
    // SetInventorySlot path would encode as CreativeInventoryAction, which
    // survival servers reject.
    auto onSlotChanged = remoteJava
        ? Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotChangedCallback(
              [](int, const inventory::ItemStack&) {})
        : Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotChangedCallback(
              [this](int slot, const inventory::ItemStack& stack) {
                  auto packet = std::make_shared<network::packet::c2s::play::SetInventorySlotC2SPacket>();
                  packet->slot = slot;
                  packet->stack = stack;
                  if (integratedClient_) {
                      integratedClient_->getNetworkHandler()->sendPacket(packet);
                  }
              });
    auto onClose = [this, self]() { openScreen_(self); };

    // Java protocol: the player inventory is container 0 — clicks go out as
    // ClickWindow with internal indices mapped to Java window slots.
    Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback onSlotClick;
    if (remoteJava) {
        onSlotClick = [this](int internalSlot, int button, int actionType,
                             const inventory::ItemStack& carried) {
            const int javaSlot = network::java::internalPlayerSlotToJava(internalSlot);
            if (!integratedClient_ || javaSlot < 0) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::ClickWindowC2SPacket>();
            packet->syncId = 0;
            packet->slot = javaSlot;
            packet->button = button;
            packet->actionType = static_cast<
                network::packet::c2s::play::ClickWindowC2SPacket::ActionType>(actionType);
            packet->transactionId = ++containerTransactionId_;
            packet->stack = carried;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
    }

    // Like Java's InventoryScreen.tick(): creative players get the creative
    // inventory, everyone else gets the survival inventory.
    if (gameMode_ == "creative") {
        openScreen_(std::make_shared<Client::Gui::Screens::InGame::CreativeInventoryScreen>(
            playerInventory_, onSlotChanged, onClose, onSlotClick));
    } else {
        openScreen_(std::make_shared<Client::Gui::Screens::InGame::InventoryScreen>(
            playerInventory_, onSlotChanged, onClose, onSlotClick));
    }
}

void InGameScreen::openDeathScreen() {
    if (!openScreen_) return;
    auto self = std::static_pointer_cast<InGameScreen>(shared_from_this());

    // Java DeathScreen respawn button: player.requestRespawn() then back to
    // the game (openScreen(null)).
    auto respawn = [this, self]() {
        auto packet = std::make_shared<network::packet::c2s::play::ClientCommandC2SPacket>();
        packet->mode = network::packet::c2s::play::ClientCommandC2SPacket::Mode::PERFORM_RESPAWN;
        if (integratedClient_) {
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        }
        openScreen_(self);
    };

    auto quitToTitle = [this]() {
        if (returnToTitle_) returnToTitle_();
    };

    auto quit = [this, self, respawn, quitToTitle]() {
        if (hardcore_) {
            // Java hardcore: the second button opens the TitleScreen directly.
            quitToTitle();
            return;
        }
        // Java wraps the title-screen action in a ConfirmScreen; "no" respawns.
        auto confirm = std::make_shared<ConfirmScreen>(
            translated("deathScreen.quit.confirm"), "",
            translated("deathScreen.titleScreen"), translated("deathScreen.respawn"),
            [respawn, quitToTitle](bool confirmed) {
                if (confirmed) quitToTitle();
                else respawn();
            });
        openScreen_(confirm);
    };

    openScreen_(std::make_shared<DeathScreen>("", hardcore_, respawn, quit));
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
            if (returnToTitle_) returnToTitle_();
        }
    );
    openScreen_(menu);
}

} // namespace Client::Gui
