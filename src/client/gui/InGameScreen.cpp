#include "client/gui/InGameScreen.h"
#include "client/input/KeyboardInput.h"
#include "client/remote/RemoteControl.h"
#include "client/remote/RemoteControlServer.h"
#include "client/MapTextureCache.h"
#include "client/ItemCooldowns.h"
#include "client/StatusEffects.h"
#include "effect/StatusEffect.h"
#include "enchantment/Enchantment.h"
#include "entity/EntityType.h"
#include "entity/BoatEntity.h"
#include "entity/HorseEntity.h"
#include "entity/EndCrystalEntity.h"
#include "entity/ItemFrameEntity.h"
#include "server/command/LocateCommand.h"
#include "item/Item.h"
#include "item/ElytraItem.h"
#include "inventory/ItemRegistry.h"
#include "client/gui/GameMenuScreen.h"
#include "client/gui/SettingsScreen.h"
#include "client/gui/ChatScreen.h"
#include "client/gui/DeathScreen.h"
#include "client/gui/CreditsScreen.h"
#include "client/gui/ConfirmScreen.h"
#include "util/text/TextPackage.h"
#include "client/gui/screen/ingame/InventoryScreen.h"
#include "client/gui/screen/ingame/CreativeInventoryScreen.h"
#include "client/gui/screen/ingame/ChestScreen.h"
#include "client/gui/screen/ingame/AnvilScreen.h"
#include "client/gui/screen/ingame/CraftingScreen.h"
#include "client/gui/screen/ingame/FurnaceScreen.h"
#include "client/gui/screen/ingame/BrewingStandScreen.h"
#include "client/gui/screen/ingame/HopperScreen.h"
#include "client/gui/screen/ingame/MerchantScreen.h"
#include "client/gui/screen/ingame/EnchantScreen.h"
#include "client/gui/screen/ingame/BookEditScreen.h"
#include "client/gui/screen/ingame/BookScreen.h"
#include "client/ClientChunkManager.h"
#include "network/packet/BookUpdateC2SPacket.h"
#include "client/gui/hud/InGameHud.h"
#include "client/gui/StatsScreen.h"
#include "client/gui/AdvancementsScreen.h"
#include "client/IntegratedClient.h"
#include "enchantment/Enchantment.h"
#include "stat/Stats.h"
#include "block/Blocks.h"
#include "render/EnvironmentState.h"
#include "render/Window.h"
#include "world/ChunkDistance.h"
#include "world/WorldGenSettings.h"
#include "world/WorldSaveHandler.h"
#include "world/structure/StructureContext.h"
#include "world/structure/StructureManager.h"
#include "world/structure/VillageGenerator.h"
#include "world/gen/BiomeRegistry.h"
#include "network/packet/UpdatePlayerAbilitiesC2SPacket.h"
#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/packet/SetChestSlotC2SPacket.h"
#include "network/packet/RenameItemC2SPacket.h"
#include "network/packet/SetCraftingSlotC2SPacket.h"
#include "network/packet/CraftResultC2SPacket.h"
#include "network/packet/CloseContainerC2SPacket.h"
#include "network/packet/MerchantTradeC2SPacket.h"
#include "network/packet/VehicleMoveC2SPacket.h"
#include "network/packet/PlayerInputC2SPacket.h"
#include "network/packet/SetEnchantingSlotC2SPacket.h"
#include "network/packet/EnchantItemC2SPacket.h"
#include "network/packet/DropItemStackC2SPacket.h"
#include "network/packet/ClickWindowC2SPacket.h"
#include "network/JavaProtocolMapping.h"
#include "network/packet/ScoreboardPackets.h"
#include "network/packet/AdvancementTabC2SPacket.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "network/packet/TitleS2CPacket.h"
#include "network/packet/PlayerAbilitiesS2CPacket.h"
#include "util/Logger.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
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
#include <chrono>

namespace Client::Gui {
namespace {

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
                           bool hardcore,
                           std::filesystem::path assetsRoot)
    : Screen("in_game")
    , window_(window)
    , gameRenderer_(std::move(gameRenderer))
    , integratedClient_(std::move(integratedClient))
    , chunkManager_(std::make_shared<client::ClientChunkManager>(std::move(snapshot)))
    , snapshot_(chunkManager_->snapshot())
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
    , assetsRoot_(std::move(assetsRoot))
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
    fx_.setAssetRoot(assetsRoot_);

    // Java ClientPlayerEntity.input: KeyboardInput polls the GameOptions key
    // bindings; F3-combo swallowed keys stay inert (Java's swallowed press
    // clears the KeyBinding state until physical release).
    input_ = std::make_unique<client::input::KeyboardInput>(
        gameOptions_, [this](int key) {
            return window_.isKeyDown(key) && f3SwallowedKeys_.count(key) == 0;
        });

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
            inventory::ItemStack stack(itemId, item.count, item.damage);
            stack.customName = item.customName;
            enchantment::decodeEnchants(stack, item.enchants);
            stack.bookPages = inventory::decodeBookPages(item.bookPages);
            stack.bookTitle = item.bookTitle;
            stack.bookAuthor = item.bookAuthor;
            stack.bookGeneration = item.bookGeneration;
            playerInventory_->setSlotByIndex(item.slot, stack);
        }
        playerInventory_->setSelectedSlot(std::clamp(
            savedPlayer->selectedSlot, 0, inventory::PlayerInventory::HOTBAR_SIZE - 1));
    }
    if (remoteJava) {
        // PlayerInventory's ctor seeds test items for local play — a remote
        // server must start with a truly empty inventory.
        playerInventory_->clear();
    }

    // Java MinecraftClient.interactionManager: all player-initiated world
    // interaction (item use, block breaking, entity attacks) lives in the
    // interaction manager; this screen only forwards raw input to it.
    interactionManager_ =
        std::make_unique<client::network::ClientPlayerInteractionManager>(
            player_, playerInventory_);
    interactionManager_->setSendPacket([this](std::shared_ptr<network::Packet> packet) {
        if (integratedClient_ && integratedClient_->getNetworkHandler()) {
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        }
    });
    interactionManager_->setWorldSnapshot([this]() { return snapshot_; });
    interactionManager_->setGameModeProvider([this]() { return gameMode_; });
    interactionManager_->setPredictBlock(
        [this](int x, int y, int z, std::uint16_t state) {
            chunkManager_->predictBlock(x, y, z, state);
        });
    // ClientChunkManager callbacks: snapshot swaps notify ClientWorld, recenter
    // requests go back to the network handler, and dirty marks reach the
    // mesh builder through the screen's existing helpers.
    chunkManager_->setSnapshotCallback([this](const auto& snap) {
        if (clientWorld_) clientWorld_->setSnapshot(snap);
    });
    chunkManager_->setRequestChunksCallback([this](double x, double z, int d) {
        if (integratedClient_) integratedClient_->requestChunksAroundPlayer(x, z, d);
    });
    chunkManager_->setChunkDirtyCallback(
        [this](int cx, int cz) { markChunkAndAdjacentChunksDirty(cx, cz); });
    chunkManager_->setBlockDirtyCallback(
        [this](int x, int z) { markBlockAndAdjacentChunksDirty(x, z); });
    interactionManager_->setEntityPicker(
        [this](double reach) { return pickEntityTarget(reach); });
    // Timestamp local attacks so kill/damage-dealt stats can attribute
    // server-reported entity damage back to the player (Java does this
    // server-side in ServerStatHandler; we only have the client view).
    interactionManager_->setOnEntityAttack([this](int entityId) {
        recentAttacks_[entityId] = std::chrono::steady_clock::now();
        if (recentAttacks_.size() > 256) recentAttacks_.clear();
    });
    // Java ClientPlayerEntity.openEditBookScreen: right-clicking a
    // writable_book opens the BookEditScreen for that hand.
    // Java EnchantmentHelper.getEquipmentLevel: armor enchant lookup for
    // client-side prediction (depth strider water speed).
    player_.setEquipmentEnchantProvider([inv = playerInventory_](int enchId) {
        int level = 0;
        if (inv) {
            for (const auto& stack : inv->armor) {
                if (stack.isEmpty()) continue;
                level = std::max(level, enchantment::effectiveLevel(stack, enchId));
            }
        }
        return level;
    });
    interactionManager_->setBookEditorOpener(
        [this](const inventory::ItemStack& book, int hand) {
            openBookEditScreen(book, hand);
        });
    // Java ElytraItem + FireworkItem wiring: the elytra-usability check
    // feeds ClientPlayerEntity's START_FALL_FLYING condition, the rocket
    // callbacks drive the client-side boost/trail/burst visuals, and the
    // launcher predicts useOnBlock rockets (server consumes the stack).
    player_.setFallFlyingHooks(
        [inv = playerInventory_]() {
            if (!inv) return false;
            const auto& chest = inv->armor[1]; // armor[1] = CHEST slot
            if (chest.isEmpty()) return false;
            if (const auto* def = inventory::ItemRegistry::byId(chest.item);
                def && def->identifier == "minecraft:elytra")
                return item::ElytraItem::isUsable(chest);
            return false;
        },
        [this]() {
            auto packet = std::make_shared<
                network::packet::c2s::play::ClientCommandC2SPacket>();
            packet->mode = network::packet::c2s::play::ClientCommandC2SPacket::Mode::START_FALL_FLYING;
            if (integratedClient_ && integratedClient_->getNetworkHandler())
                integratedClient_->getNetworkHandler()->sendPacket(packet);
        });
    player_.setFireworkCallbacks(
        [this](double x, double y, double z, double vx, double vy, double vz) {
            fx_.spawnFireworkTrail(x, y, z, vx, vy, vz);
        },
        [this](double x, double y, double z,
               const std::vector<inventory::FireworkExplosion>& explosions) {
            fx_.spawnFireworkBurst(x, y, z, explosions);
        });
    // Java LivingEntity.travel FLY_INTO_WALL: the client detects the
    // elytra wall hit (server has no velocity) and reports the damage.
    player_.setElytraWallHitCallback([this](float damage) {
        auto packet = std::make_shared<
            network::packet::c2s::play::ClientCommandC2SPacket>();
        packet->mode = network::packet::c2s::play::ClientCommandC2SPacket::Mode::ELYTRA_WALL_HIT;
        packet->mountJumpHeight = static_cast<std::int32_t>(
            std::lround(damage * 1000.0f));
        if (integratedClient_ && integratedClient_->getNetworkHandler())
            integratedClient_->getNetworkHandler()->sendPacket(packet);
    });
    interactionManager_->setFireworkLauncher(
        [this](double x, double y, double z, const inventory::ItemStack& stack) {
            fx_.spawnFireworkRocketFx(x, y, z, stack);
        });

    // Java ServerStatHandler persists stats to stats/<uuid>.json — load on
    // world entry, save on destruction and every ~5 minutes in tick().
    {
        std::string fileName = playerUuid_.empty() ? gameOptions_.playerName : playerUuid_;
        if (fileName.empty()) fileName = "player";
        for (char& c : fileName) {
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' ||
                  c == '-' || c == '.')) c = '_';
        }
        statsFilePath_ = gameOptions_.dataDirectory() / "stats" / (fileName + ".json");
        stat::handler().load(statsFilePath_);
    }

    // Initialize HUD
    inGameHud_ = std::make_unique<Client::Gui::Hud::InGameHud>(playerInventory_);
    // Java AttackIndicator.CROSSHAIR: progress = ticks since last attack
    // over the held item's charge time (20 / ATTACK_SPEED).
    inGameHud_->setAttackProgressProvider([this]() {
        int itemId = -1;
        const int sel = playerInventory_->getSelectedSlot();
        if (sel >= 0 && sel < inventory::PlayerInventory::HOTBAR_SIZE)
            itemId = playerInventory_->main[sel].item;
        auto attrs = inventory::combatAttributesForItem(itemId);
        // Java StatusEffects ATTACK_SPEED modifiers (HASTE/MINING_FATIGUE).
        const int hasteAmp =
            ::client::StatusEffects::amplifier(effect::Id::HASTE);
        const int fatigueAmp =
            ::client::StatusEffects::amplifier(effect::Id::MINING_FATIGUE);
        if (hasteAmp >= 0) attrs.attackSpeed *= 1.0f + 0.1f * (hasteAmp + 1);
        if (fatigueAmp >= 0)
            attrs.attackSpeed = std::max(
                0.0f, attrs.attackSpeed * (1.0f - 0.1f * (fatigueAmp + 1)));
        return player_.attackCooldownProgress(attrs.attackSpeed);
    });

    player_.setPosition(spawnX, spawnY, spawnZ, spawnYaw, spawnPitch);
    // Java player NBT Dimension tag decides which world snapshot the client
    // starts with (server DimensionChange packets update it afterwards).
    // Remote servers always report their own dimension via GameJoin /
    // PlayerRespawn — trusting stale local playerdata here could filter out
    // every incoming chunk.
    if (savedPlayer && !remoteJava) {
        dimension_ = static_cast<int>(::world::dimensionFromNbtId(savedPlayer->dimension));
        chunkManager_->setDimension(dimension_);
    }
    player_.setGameMode(gameMode_ == "creative" ? 1 : gameMode_ == "adventure" ? 2 :
                        gameMode_ == "spectator" ? 3 : 0);
    player_.initializeMovementTracking();
    const auto chunkLoadQueue = chunkLoadQueue_;
    const auto chunkManager = chunkManager_;
    const auto chatMessageQueue = chatMessageQueue_;
    integratedClient_->setPlayerPositionCallback([chunkLoadQueue](double x, double y, double z, float yaw, float pitch, int flags) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->playerPosition = ChunkLoadQueue::PlayerPositionUpdate{x, y, z, yaw, pitch, flags};
    });

    // Set up chat message callback
    integratedClient_->setChatMessageCallback([chatMessageQueue](const std::string& message, const std::string& componentJson) {
        std::lock_guard<std::mutex> lock(chatMessageQueue->mutex);
        ChatMessage chat;
        chat.text = message;
        chat.componentJson = componentJson;
        chatMessageQueue->messages.push_back(std::move(chat));
        while (chatMessageQueue->messages.size() > 10) {
            chatMessageQueue->messages.pop_front();
        }
    });

    // Set up chunk data callback - receive chunks from server
    integratedClient_->setChunkDataCallback([chunkManager](int chunkX, int chunkZ,
                                                             const std::vector<std::uint16_t>& blocks,
                                                             const std::vector<std::uint8_t>& biomes,
                                                             int dimension) {
        client::ClientChunkManager::LoadedChunk chunk;
        chunk.chunkX = chunkX;
        chunk.chunkZ = chunkZ;
        chunk.dimension = dimension;
        chunk.blocks = blocks;
        chunk.biomes = biomes;

        std::lock_guard<std::mutex> lock(chunkManager->queue().mutex);
        chunkManager->queue().chunks.push_back(std::move(chunk));
        if (chunkTraceEnabled()) {
            ::util::Logger::debug("ChunkNet",
                "RX dim=" + std::to_string(dimension) + " chunk=" +
                std::to_string(chunkX) + "," + std::to_string(chunkZ) +
                " queued=" + std::to_string(chunkManager->queue().chunks.size()));
        }
    });
    integratedClient_->getNetworkHandler()->setBlockUpdateCallback([chunkManager](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkManager->queue().mutex);
        chunkManager->queue().blockUpdates.push_back({packet.blockX, packet.blockY, packet.blockZ,
                                                 static_cast<std::uint16_t>(packet.blockState),
                                                 packet.dimension});
    });
    integratedClient_->setDimensionChangeCallback([chunkLoadQueue, chunkManager](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        // Java DimensionChangeS2CPacket carries the dimension key for all
        // three dimensions — keep the End distinct (was collapsed to 0,
        // which made End chunk packets fail the dimension_ filter and left
        // stale Overworld chunks/meshes visible in the End).
        {
            std::lock_guard<std::mutex> chunkLock(chunkManager->queue().mutex);
            chunkManager->queue().pendingDimension = static_cast<int>(
                ::world::dimensionFromName(packet.dimension));
        }
        if (packet.gameMode >= 0 && packet.gameMode <= 3) {
            chunkLoadQueue->gameModeId = packet.gameMode;
        }
    });
    integratedClient_->getNetworkHandler()->setGameModeCallback([chunkLoadQueue](int gameModeId) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->gameModeId = gameModeId;
    });
    integratedClient_->getNetworkHandler()->setGameWonCallback([chunkLoadQueue](float value) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->gameWonValues.push_back(value);
    });
    integratedClient_->getNetworkHandler()->setEntityDamageCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityDamageUpdates.push_back({packet.entityId, packet.health, packet.dead,
            packet.x, packet.y, packet.z, packet.velocityX, packet.velocityY, packet.velocityZ,
            packet.critical, packet.strong, packet.sprintKnockback, packet.fireTicks});
    });
    integratedClient_->getNetworkHandler()->setCooldownUpdateCallback(
        [](int itemId, int cooldown) {
            client::ItemCooldowns::set(itemId, cooldown);
        });
    // Java PlayerAbilitiesS2CPacket -> ClientPlayerEntity abilities: the
    // server pushes flags on join and every gamemode change. Queued like
    // the other network updates and applied on the client tick.
    integratedClient_->getNetworkHandler()->setAbilitiesCallback(
        [chunkLoadQueue](const ::network::packet::s2c::play::PlayerAbilitiesS2CPacket& p) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->abilities = ChunkLoadQueue::AbilitiesUpdate{
                p.invulnerable, p.flying, p.allowFlying, p.creativeMode,
                p.flySpeed, p.walkSpeed};
        });
    integratedClient_->getNetworkHandler()->setEntityPositionCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityPositionUpdates.push_back({packet.id, packet.x, packet.y, packet.z,
                                                         packet.yaw, packet.pitch, packet.onGround,
                                                         packet.swell});
    });
    integratedClient_->getNetworkHandler()->setEntityVelocityCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityVelocityUpdates.push_back({packet.entityId, packet.velocityX,
                                                         packet.velocityY, packet.velocityZ,
                                                         packet.additive});
    });
    integratedClient_->getNetworkHandler()->setEntityHeadYawCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityHeadYawUpdates.push_back({packet.entityId, packet.headYaw});
    });
    integratedClient_->getNetworkHandler()->setEntityStatusCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityStatusUpdates.push_back({packet.entityId, packet.status});
    });
    integratedClient_->getNetworkHandler()->setStatisticsCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        for (const auto& entry : packet.entries)
            chunkLoadQueue->statUpdates.push_back(entry);
    });
    integratedClient_->getNetworkHandler()->setTitleCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->titleUpdates.push_back(
            {packet.action, packet.title, packet.fadeInTicks,
             packet.stayTicks, packet.fadeOutTicks});
    });
    integratedClient_->getNetworkHandler()->setExplosionCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->explosionUpdates.push_back({packet.x, packet.y, packet.z,
                                                    packet.radius, packet.playerVelocityX,
                                                    packet.playerVelocityY,
                                                    packet.playerVelocityZ});
    });
    integratedClient_->getNetworkHandler()->setParticleCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->particleUpdates.push_back(packet);
    });
    integratedClient_->getNetworkHandler()->setWorldEventCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->worldEventUpdates.push_back(packet);
    });
    integratedClient_->getNetworkHandler()->setUnloadChunkCallback([chunkManager](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkManager->queue().mutex);
        chunkManager->queue().chunkUnloadUpdates.push_back({packet.chunkX, packet.chunkZ});
    });
    integratedClient_->getNetworkHandler()->setEntitySpawnCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entitySpawnUpdates.push_back({packet.id, static_cast<int>(packet.entityData),
                                                      packet.x, packet.y, packet.z, packet.dimension,
                                                      packet.showBottom, packet.yaw, packet.pitch});
    });
    integratedClient_->getNetworkHandler()->setEntityVariantCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->entityVariantUpdates.push_back(
                {packet.entityId, packet.variant});
        });
    integratedClient_->getNetworkHandler()->setEntityBeamTargetCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->entityBeamTargetUpdates.push_back(
                {packet.entityId, packet.has, packet.x, packet.y, packet.z});
        });
    integratedClient_->getNetworkHandler()->setEntityEmoteCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->entityEmoteUpdates.push_back(
                {packet.entityId, packet.emote});
        });
    integratedClient_->getNetworkHandler()->setEntityDespawnCallback([chunkLoadQueue](const auto& packet) {
        std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
        chunkLoadQueue->entityDespawnIds.push_back(packet.entityId);
    });
    integratedClient_->getNetworkHandler()->setPassengersCallback(
        [this](const auto& packet) {
            ridingVehicleId_ = packet.vehicleId;
            if (packet.vehicleId < 0) {
                // Java stopRiding: step off the vehicle to the side.
                player_.setPosition(player_.getX() + 1.0,
                                    player_.getY(), player_.getZ());
                lastBoatPaddleLeft_ = lastBoatPaddleRight_ = false;
            }
        });
    integratedClient_->getNetworkHandler()->setPlayerKnockbackCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->playerKnockbackUpdates.push_back(
                {packet.xMovement, packet.zMovement, packet.speed});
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
    integratedClient_->getNetworkHandler()->setExperienceUpdateCallback(
        [chunkLoadQueue](float progress, int level, int total) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->experience = {progress, level, total};
        });
    integratedClient_->getNetworkHandler()->setDroppedItemSpawnCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->droppedItemSpawns.push_back(
                {packet.entityId, packet.itemId, packet.count, packet.x, packet.y, packet.z,
                 packet.dimension});
        });
    integratedClient_->getNetworkHandler()->setExperienceOrbSpawnCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->experienceOrbSpawns.push_back(
                {packet.entityId, packet.x, packet.y, packet.z, packet.xpValue});
        });
    integratedClient_->getNetworkHandler()->setItemFrameUpdateCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->itemFrameUpdates.push_back(
                {packet.entityId, packet.itemId, packet.count, packet.mapId,
                 packet.rotation});
        });
    integratedClient_->getNetworkHandler()->setWorldTimeCallback(
        [chunkLoadQueue](std::int64_t /*time*/, std::int64_t timeOfDay) {
            // Store the raw value — applyWorldTimeUpdate normalizes for the
            // day cycle but keeps the unbounded value for the moon phase
            // (Java DimensionType.method_28531 divides by 24000).
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->worldTimeOfDay =
                static_cast<double>(timeOfDay);
        });
    integratedClient_->getNetworkHandler()->setWeatherCallback(
        [chunkLoadQueue](int reason, float value) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->weatherUpdates.emplace_back(reason, value);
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
                    {packet.action, entry.uuidHex, entry.name, entry.skinUrl,
                     entry.gameMode, entry.latency});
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
                 packet.style, packet.flags});
        });
    integratedClient_->getNetworkHandler()->setScoreboardDisplayCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->scoreboardDisplayUpdates.push_back(
                {packet.position, packet.objectiveName});
        });
    integratedClient_->getNetworkHandler()->setScoreboardObjectiveCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->scoreboardObjectiveUpdates.push_back(
                {packet.name, packet.action, packet.displayTextJson, packet.type});
        });
    integratedClient_->getNetworkHandler()->setScoreboardScoreCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->scoreboardScoreUpdates.push_back(
                {packet.entityName, packet.action, packet.objectiveName,
                 packet.value, packet.hasValue});
        });
    integratedClient_->getNetworkHandler()->setTeamsCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            ChunkLoadQueue::TeamsUpdate update;
            update.teamName = packet.teamName;
            update.action = packet.action;
            update.displayNameJson = packet.displayNameJson;
            update.prefixJson = packet.prefixJson;
            update.suffixJson = packet.suffixJson;
            update.flags = packet.flags;
            update.nameTagVisibility = packet.nameTagVisibility;
            update.color = packet.color;
            update.players = packet.players;
            chunkLoadQueue->teamsUpdates.push_back(std::move(update));
        });
    integratedClient_->getNetworkHandler()->setAdvancementsCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->advancementPackets.push_back(packet);
        });
    integratedClient_->getNetworkHandler()->setSelectAdvancementTabCallback(
        [chunkLoadQueue](bool hasTab, const std::string& tabId) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->advancementTabSelects.push_back({hasTab, tabId});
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
            update.containerType = packet.containerType;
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
        [chunkLoadQueue](int syncId, int windowSlot, const auto& stack) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->containerSlotUpdates.push_back(
                {syncId, windowSlot, stack});
        });
    integratedClient_->getNetworkHandler()->setContainerCloseCallback(
        [chunkLoadQueue](int syncId) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->containerCloseSyncIds.push_back(syncId);
        });
    integratedClient_->getNetworkHandler()->setContainerPropertyUpdateCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            chunkLoadQueue->containerPropertyUpdates.push_back(
                {packet.syncId, packet.propertyId, packet.value});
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
    integratedClient_->getNetworkHandler()->setOpenMerchantCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            ChunkLoadQueue::MerchantUpdate update;
            update.entityId = packet.entityId;
            update.title = packet.title;
            update.level = packet.level;
            update.experience = packet.experience;
            update.offers = packet.offers;
            chunkLoadQueue->merchantUpdates.push_back(std::move(update));
        });
    integratedClient_->getNetworkHandler()->setOpenEnchantingCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            ChunkLoadQueue::EnchantUpdate update;
            update.packet = packet;
            chunkLoadQueue->enchantUpdates.push_back(std::move(update));
        });
    integratedClient_->getNetworkHandler()->setOpenWrittenBookCallback(
        [chunkLoadQueue](const auto& packet) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue->mutex);
            ChunkLoadQueue::OpenBookUpdate update;
            update.hand = packet.hand;
            chunkLoadQueue->openBookUpdates.push_back(std::move(update));
        });

    // The constructor hands the manager the joined-world snapshot; it
    // bumps revision and centers the tracking so the first tick issues
    // chunk requests.
    chunkManager_->noteExternalSnapshot();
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
    debugFpsSampleTime_ = std::chrono::steady_clock::now();
    // ::util::Logger::info("World", "InGameScreen: entered world (seed=" + std::to_string(worldSeed_) + ")");
}

InGameScreen::~InGameScreen() {
    client::ItemCooldowns::clearAll();
    // Java counts LEAVE_GAME server-side (PlayerManager) and syncs it back;
    // for local play we count it once per world session here. The screen
    // object survives pause-menu swaps (the menu holds a shared_ptr) and is
    // only destroyed on real world exit — removed() fires on every sub-screen
    // open, so it can't be used for this.
    stat::recordCustom("minecraft:leave_game");
    stat::handler().save(statsFilePath_);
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
                item.damage = stack.damage;
                item.customName = stack.customName;
                item.enchants = enchantment::encodeEnchants(stack);
                item.bookPages = inventory::encodeBookPages(stack.bookPages);
                item.bookTitle = stack.bookTitle;
                item.bookAuthor = stack.bookAuthor;
                item.bookGeneration = stack.bookGeneration;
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
    chunkManager_->markViewDistanceChanged();
}

void InGameScreen::tick() {
    auto& profiler = util::FrameProfiler::instance();
    // Once per second roll the accumulated frame-profiler timings into the
    // tree the pie chart displays (Java resets its profiler every frame;
    // our 1s window keeps the percentages stable like the old flat map).
    const auto windowNow = std::chrono::steady_clock::now();
    if (windowNow - debugPieWindowStart_ >= std::chrono::seconds(1)) {
        debugPieWindowStart_ = windowNow;
        debugPieTree_ = profiler.snapshot();
        profiler.reset();
    }
    // Java clientTick profiler sections: the first markPhase pushes a
    // child of "tick" (pushed by MinecraftClient::run); each later call
    // swaps to a sibling, matching ProfilerSystem.swap semantics.
    bool profOpen = false;
    const char* tickPhase = "entry";
    auto markPhase = [&](const char* name) {
        if (profOpen) profiler.swap(name);
        else { profiler.push(name); profOpen = true; }
        tickPhase = name;
    };
    markPhase("pendingConnection");
    try {
    // A non-pausing screen (inventory) may be open: the world keeps ticking,
    // but player input is frozen while the cursor is unlocked.
    const bool uiOpen = !window_.isCursorLocked();
    applyPlayerPositionUpdate();
    applyGameModeUpdate();
    applyAbilitiesUpdate();
    applyGameWonUpdates();
    applyVitalsUpdate();
    applyExperienceUpdate();

    // World clock: 20 TPS -> +1 timeOfDay tick per client tick. Real
    // servers re-sync via WorldTimeUpdateS2CPacket; single-player just
    // runs the cycle locally.
    worldTimeTicks_ = std::fmod(worldTimeTicks_ + 1.0, 24000.0);
    worldTimeTotal_ += 1.0;
    // Sleep overlay lifetime (~5s at 20 TPS): fade in, hold, fade out.
    // if (sleepOverlayTicks_ >= 0.0) {
    //     sleepOverlayTicks_ += 1.0;
    //     if (sleepOverlayTicks_ > 100.0) sleepOverlayTicks_ = -1.0;
    // }
    // Java World.tickWeather: rain/thunder gradients ease toward targets.
    // Java ServerWorld.tickWeather eases gradients linearly at 0.01/tick;
    // reason 7/8 packets override with the server's exact value anyway.
    rainLevel_ += std::clamp(rainTarget_ - rainLevel_, -0.01f, 0.01f);
    thunderLevel_ += std::clamp(thunderTarget_ - thunderLevel_, -0.01f, 0.01f);
    markPhase("keyboard");

    // Client-side status-effect bookkeeping: durations tick down once per
    // client tick; visual strengths ease toward their targets.
    ::client::StatusEffects::tick();
    {
        const bool nv = ::client::StatusEffects::has(effect::Id::NIGHT_VISION);
        nightVisionStrength_ += ((nv ? 1.0f : 0.0f) - nightVisionStrength_) *
                                0.05f;
        const bool blind = ::client::StatusEffects::has(effect::Id::BLINDNESS);
        blindnessAlpha_ += ((blind ? 1.0f : 0.0f) - blindnessAlpha_) * 0.05f;
    }

    // Java ClientPlayerEntity.updateNausea: standing inside a nether portal
    // raises the portal-overlay strength (+0.0125/tick); leaving decays it
    // (-0.05/tick). The overlay itself is drawn in renderPortalOverlay.
    // The NAUSEA status effect drives the same overlay in Java.
    {
        bool insidePortal = ::client::StatusEffects::has(effect::Id::NAUSEA);
        if (clientWorld_) {
            const int bx = static_cast<int>(std::floor(player_.getX()));
            const int by = static_cast<int>(std::floor(player_.getY()));
            const int bz = static_cast<int>(std::floor(player_.getZ()));
            const auto portalAt = [&](int wx, int wy, int wz) {
                return block::Blocks::fromRawId(
                    clientWorld_->getBlockId(wx, wy, wz)).name ==
                    "minecraft:nether_portal";
            };
            insidePortal = insidePortal || portalAt(bx, by, bz) ||
                           portalAt(bx, by + 1, bz);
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
        stat::recordCustom("minecraft:deaths");
        openDeathScreen();
    } else if (!playerDead) {
        deathScreenOpened_ = false;
    }
    const bool deadOrUi = playerDead || uiOpen;
    double mouseDeltaX = 0.0;
    double mouseDeltaY = 0.0;
    window_.getMouseDelta(mouseDeltaX, mouseDeltaY);
    if (!deadOrUi) player_.look(mouseDeltaX, mouseDeltaY, mouseSensitivity_, invertYMouse_);
    // Java Keyboard.onKey: F3 toggles the debug HUD on release, and only
    // when no F3+key combo fired during the hold (switchF3State).
    const bool f3Down = window_.isKeyDown(GLFW_KEY_F3);
    if (f3WasDown_ && !f3Down) {
        if (!f3ComboUsed_) {
            debugOverlay_ = !debugOverlay_;
            // Java Keyboard.onKey F3-release: debugProfilerEnabled =
            // debugEnabled && hasShiftDown (pie chart), debugTpsEnabled =
            // debugEnabled && hasAltDown (FPS/TPS graphs). Both clear while
            // the debug HUD is off, so the overlays only exist alongside it.
            if (debugOverlay_) {
                if (window_.isKeyDown(GLFW_KEY_LEFT_SHIFT) ||
                    window_.isKeyDown(GLFW_KEY_RIGHT_SHIFT))
                    showProfilerPie_ = true;
                if (window_.isKeyDown(GLFW_KEY_LEFT_ALT) ||
                    window_.isKeyDown(GLFW_KEY_RIGHT_ALT))
                    showFpsGraph_ = true;
            } else {
                showProfilerPie_ = false;
                showFpsGraph_ = false;
            }
        }
        f3ComboUsed_ = false;
    }
    f3WasDown_ = f3Down;
    // A consumed combo key stays inert until physically released, matching
    // Java's KeyBinding.setKeyPressed(keyCode, false) on the swallowed press.
    for (auto it = f3SwallowedKeys_.begin(); it != f3SwallowedKeys_.end();) {
        if (!window_.isKeyDown(*it)) it = f3SwallowedKeys_.erase(it);
        else ++it;
    }
    const auto moveKeyDown = [this](int key) {
        return window_.isKeyDown(key) && f3SwallowedKeys_.count(key) == 0;
    };
    // Java ClientPlayerEntity.tickMovement: input.tick(isHoldingSneakKey())
    // rescales movement by 0.3 while the sneak key is held.
    const bool sneakKeyDown = gameOptions_.keySneak >= 0 &&
        moveKeyDown(gameOptions_.keySneak);
    input_->tick(sneakKeyDown);
    // Remote-control channel (--remote-control): drains queued commands,
    // steers walkto goals, and returns held inputs that OR into the
    // keyboard state below — a human can keep playing at the same time.
    client::remote::RemoteControlServer::InputState remoteInputs;
    if (auto* remoteControl = client::remote::activeServer()) {
        auto networkHandler = integratedClient_->getNetworkHandler();
        remoteControl->service(player_, *interactionManager_,
                               networkHandler.get(), gameMode_,
                               playerHealth_,
                               [this] { window_.requestClose(); });
        remoteInputs = remoteControl->inputState();
    }
    // Java KeyBinding-driven input: pressing* come from KeyboardInput, which
    // polls the rebindable GameOptions keys; remote-control inputs OR in.
    const bool sprintKeyDown = gameOptions_.keySprint >= 0 &&
        moveKeyDown(gameOptions_.keySprint);
    player_.setInput(!deadOrUi && (input_->pressingForward || remoteInputs.forward),
                     !deadOrUi && (input_->pressingBack || remoteInputs.backward),
                     !deadOrUi && (input_->pressingLeft || remoteInputs.left),
                     !deadOrUi && (input_->pressingRight || remoteInputs.right),
                     !deadOrUi && (input_->jumping || remoteInputs.jump),
                     !deadOrUi && (input_->sneaking || remoteInputs.sneak),
                     !deadOrUi && (sprintKeyDown || remoteInputs.sprint));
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
    markPhase("level");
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
    const bool playerInsideSnapshot =
        clientWorld_->containsPosition(player_.getX(), player_.getZ());
    if (playerInsideSnapshot) {
        player_.tickMovement(*clientWorld_);
    }
    // Java LivingEntity.tick decrements hurtTime every tick regardless of
    // whether the movement sim ran (out-of-snapshot teleports included).
    player_.tickHurtTime();
    markPhase("particles");
    fx_.updateFireworkRockets();
    markPhase("level");

    // --- Stat recording (Java Stats.custom + ClientPlayerEntity.tick) ---
    stat::recordCustom("minecraft:play_one_minute");
    if (player_.isSneaking()) stat::recordCustom("minecraft:sneak_time");
    {
        const double px = player_.getX(), py = player_.getY(), pz = player_.getZ();
        const double dx = px - statPrevX_, dy = py - statPrevY_, dz = pz - statPrevZ_;
        // Skip teleport-sized jumps: respawns/server corrections must not
        // inflate the distance stats.
        if (statPrevPosInit_ && dx * dx + dy * dy + dz * dz < 4096.0) {
            const int horizCm = static_cast<int>(std::lround(
                std::sqrt(dx * dx + dz * dz) * 100.0));
            if (horizCm > 0) {
                if (player_.isSneaking())
                    stat::recordCustom("minecraft:crouch_one_cm", horizCm);
                else if (player_.isSprinting())
                    stat::recordCustom("minecraft:sprint_one_cm", horizCm);
                else if (player_.isCreativeFlying())
                    stat::recordCustom("minecraft:fly_one_cm", horizCm);
                else if (clientWorld_ &&
                         clientWorld_->isTouchingWater(player_.getBoundingBox()))
                    stat::recordCustom("minecraft:swim_one_cm", horizCm);
                else if (player_.isOnGround())
                    stat::recordCustom("minecraft:walk_one_cm", horizCm);
            }
            if (dy < 0.0) {
                stat::recordCustom("minecraft:fall_one_cm",
                    static_cast<int>(std::lround(-dy * 100.0)));
            }
        }
        statPrevX_ = px; statPrevY_ = py; statPrevZ_ = pz;
        statPrevPosInit_ = true;
    }
    {
        // Jump counts on the rising edge of jump input while grounded.
        const bool jumpNow = !deadOrUi && input_->jumping &&
            player_.isOnGround();
        if (jumpNow && !statPrevJump_) stat::recordCustom("minecraft:jump");
        statPrevJump_ = jumpNow;
    }
    // Java autosaves stats periodically; ~5 min at 20 tps.
    if (++statTicks_ >= 6000) {
        statTicks_ = 0;
        stat::handler().save(statsFilePath_);
    }
    // Out of bounds: skip the movement sim but KEEP velocity — Java keeps
    // server velocity across teleports, and wiping it here eats knockback
    // received while arena chunks are still streaming in.
    markPhase("level");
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
    markPhase("level");
    entity::ai::AiContext animalContext;
    animalContext.collides = [this](const Math::Box& box) {
        return !clientWorld_->doesNotCollide(box);
    };
    animalContext.getBlockId = [this](int x, int y, int z) -> std::uint16_t {
        return clientWorld_ ? clientWorld_->getBlockId(x, y, z)
                            : static_cast<std::uint16_t>(0);
    };
    animalContext.setBlockId = [this](int x, int y, int z, std::uint16_t blockId) -> bool {
        return chunkManager_->setBlock(x, y, z, blockId);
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
            animal->setBurnDamageEnabled(false);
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
    for (const auto& animal : passiveAnimals_) {
        if (!animal || animal->isDead()) continue;
        // Java Entity.ticksExisted: +1 per client tick for every tracked
        // animal — drives the End crystal's spin phase. Runs before the
        // distance cull so far animals keep their phase; frozen while a
        // pausing screen is open because tick() itself is skipped.
        animal->tickAge();
        const int animalChunkX = static_cast<int>(std::floor(animal->getX() / 16.0));
        const int animalChunkZ = static_cast<int>(std::floor(animal->getZ() / 16.0));
        // Java ticks the ender dragon (a boss) regardless of distance —
        // it orbits the island far from the player, so the 2-chunk
        // passive-mob radius would freeze its flight animation.
        const auto* animalType = animal->getType();
        const bool isDragon = animalType &&
            animalType->identifier == "minecraft:ender_dragon";
        if (!isDragon &&
            (std::abs(animalChunkX - playerChunkX) > tickChunkRadius ||
             std::abs(animalChunkZ - playerChunkZ) > tickChunkRadius)) continue;
        const auto netIt = animalNetTargets_.find(animal->getId());
        // The vehicle the local player rides (boat or horse) is
        // client-predicted like Java's ridden entity — inputs drive
        // tickWithCollision and positions go out as VehicleMoveC2SPacket,
        // so server tracker easing must not fight the prediction.
        entity::BoatEntity* riddenBoat = nullptr;
        entity::HorseEntity* riddenHorse = nullptr;
        if (ridingVehicleId_ >= 0 && animal->getId() == ridingVehicleId_) {
            riddenBoat = dynamic_cast<entity::BoatEntity*>(animal.get());
            riddenHorse = dynamic_cast<entity::HorseEntity*>(animal.get());
        }
        const bool riddenVehicle = riddenBoat || riddenHorse;
        if (riddenBoat) {
            // Client-side the boat has no passenger list — register the
            // local player (id 1) so hasPassengers() unlocks paddle
            // thrust like Java's ridden vehicle.
            riddenBoat->addPassenger(1);
            riddenBoat->setInputs(player_.inputLeft(), player_.inputRight(),
                                  player_.inputForward(),
                                  player_.inputBackward());
        } else if (riddenHorse) {
            // Java ridden horse: strafe turns, forward/back gait, jump —
            // same control channel the server reads from PlayerInput.
            riddenHorse->addPassenger(1);
            riddenHorse->setRiderInput(
                (player_.inputRight() ? 1.0f : 0.0f) -
                    (player_.inputLeft() ? 1.0f : 0.0f),
                (player_.inputForward() ? 1.0f : 0.0f) -
                    (player_.inputBackward() ? 1.0f : 0.0f),
                player_.jumpDown());
        }
        // Server-owned entities (spawn packet seen, or any position update
        // received) are never simulated locally — like Java's remote
        // entities they only move via tracker updates. Without this, a
        // stationary server entity starts wandering on the local AI as soon
        // as its updates go stale (>300ms), then snaps back on the next
        // update. Only debug-spawned animals the server never confirmed
        // keep local prediction.
        const bool serverOwned = !riddenVehicle &&
                                 (serverSpawnedAnimalIds_.count(animal->getId()) != 0 ||
                                  netIt != animalNetTargets_.end());
        bool usedNetWalkAnim = false;
        if (serverOwned) {
            if (netIt != animalNetTargets_.end()) {
                // Server-authoritative: ease toward the latest reported
                // transform. Local AI is skipped so the two simulations
                // can't fight each other.
                auto& target = netIt->second;
                constexpr double correction = 0.4;
                animal->setPosition(animal->getX() + (target.x - animal->getX()) * correction,
                                    animal->getY() + (target.y - animal->getY()) * correction,
                                    animal->getZ() + (target.z - animal->getZ()) * correction);
                // Drive the walk cycle from the authoritative target's own
                // displacement — easing corrections otherwise register as
                // speed and make idle animals' limbs shake.
                if (!target.primed) {
                    target.primed = true;
                    target.lx = target.x; target.ly = target.y; target.lz = target.z;
                }
                const double tdx = target.x - target.lx;
                const double tdy = target.y - target.ly;
                const double tdz = target.z - target.lz;
                target.lx = target.x; target.ly = target.y; target.lz = target.z;
                const double inst = std::sqrt(tdx * tdx + tdy * tdy + tdz * tdz);
                target.smoothSpeed += (inst - target.smoothSpeed) * 0.35;
                if (target.smoothSpeed < 0.0005) target.smoothSpeed = 0.0;
                animal->updateWalkAnimationNet(
                    static_cast<float>(target.smoothSpeed));
                // The dragon's flap phase and yaw/y history ring live in
                // updateWalkAnimation, which server-owned animals skip —
                // without this its body segments freeze and it looks like
                // it teleports. speed comes from the smoothed net target.
                animal->updateDragonAnimation(
                    static_cast<float>(target.smoothSpeed));
                usedNetWalkAnim = true;
                float yawDiff = target.yaw - animal->getYaw();
                while (yawDiff > 180.0f) yawDiff -= 360.0f;
                while (yawDiff < -180.0f) yawDiff += 360.0f;
                animal->setRotation(animal->getYaw() + yawDiff * static_cast<float>(correction), target.pitch);
            }
            animal->tickStatusEffects();
        } else {
            // No server data at all (e.g. JS_TEST_ANIMAL debug spawn):
            // fall back to local prediction.
            animal->tickWithCollision(animalContext.collides, animalContext);
        }
        if (!usedNetWalkAnim) animal->updateWalkAnimation();
    }
    passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
        [](const auto& animal) { return !animal || animal->isDead(); }), passiveAnimals_.end());
    // Dropped items: advance the visual age at client tick rate (20 TPS,
    // same as Java's entity age — it drives the hover bob and the cube
    // spin in ItemEntityRenderer), simulate physics locally like Java's
    // client entity tracker (server position updates below act as
    // corrections, so items keep falling/settling even when their tracker
    // updates are out of range — this is what prevents "ghost" items
    // hanging mid-air), then ease toward the latest server position.
    for (const auto& item : droppedItems_) {
        if (!item) continue;
        item->setItemAge(item->getItemAge() + 1);
        if (clientWorld_ && !item->isEnderEye() && !item->isThrownProjectile()) {
            item->tickWithCollision(animalContext.collides,
                                    animalContext.getSlipperiness);
            const auto blockId = animalContext.getBlockId(
                static_cast<int>(std::floor(item->getX())),
                static_cast<int>(std::floor(item->getY())),
                static_cast<int>(std::floor(item->getZ())));
            item->setInWater(block::Blocks::fromRawId(blockId).name.find(
                                 "water") != std::string::npos);
        }
        const auto netIt = itemNetTargets_.find(item->getId());
        if (netIt != itemNetTargets_.end()) {
            const auto& target = netIt->second;
            constexpr double correction = 0.4;
            item->setPosition(item->getX() + (target.x - item->getX()) * correction,
                              item->getY() + (target.y - item->getY()) * correction,
                              item->getZ() + (target.z - item->getZ()) * correction);
        }
    }
    // Drop net targets for items that left the world — build the live-id
    // set once (a blast can leave hundreds of items; per-target scans are
    // O(n²) per tick).
    if (!itemNetTargets_.empty()) {
        std::unordered_set<std::int32_t> liveItemIds;
        liveItemIds.reserve(droppedItems_.size() * 2);
        for (const auto& item : droppedItems_)
            if (item) liveItemIds.insert(item->getId());
        for (auto it = itemNetTargets_.begin(); it != itemNetTargets_.end();) {
            if (liveItemIds.count(it->first)) ++it;
            else it = itemNetTargets_.erase(it);
        }
    }
    markPhase("pendingConnection");
    // Java ClientPlayerEntity.sendMovementPackets: while riding a
    // vehicle the client sends VehicleMoveC2SPacket (vehicle transform)
    // + PlayerInputC2SPacket every tick instead of player movement.
    entity::PassiveAnimalEntity* riddenVehicle = nullptr;
    entity::BoatEntity* riddenBoat = nullptr;
    if (ridingVehicleId_ >= 0) {
        for (const auto& animal : passiveAnimals_) {
            if (animal && animal->getId() == ridingVehicleId_) {
                riddenVehicle = animal.get();
                riddenBoat = dynamic_cast<entity::BoatEntity*>(animal.get());
                break;
            }
        }
        if (!riddenVehicle) ridingVehicleId_ = -1; // vehicle lost
    }
    if (riddenVehicle && integratedClient_) {
        auto move = std::make_shared<
            ::network::packet::c2s::play::VehicleMoveC2SPacket>();
        move->x = riddenVehicle->getX();
        move->y = riddenVehicle->getY();
        move->z = riddenVehicle->getZ();
        move->yaw = riddenVehicle->getYaw();
        move->pitch = riddenVehicle->getPitch();
        integratedClient_->getNetworkHandler()->sendPacket(move);
        // Java sends the rider's input state every tick while mounted —
        // the server uses sneaking for dismount.
        auto input = std::make_shared<
            ::network::packet::c2s::play::PlayerInputC2SPacket>();
        input->sideways = (player_.inputRight() ? 1.0f : 0.0f) -
                          (player_.inputLeft() ? 1.0f : 0.0f);
        input->forward = (player_.inputForward() ? 1.0f : 0.0f) -
                         (player_.inputBackward() ? 1.0f : 0.0f);
        input->jumping = player_.jumpDown();
        input->sneaking = player_.isSneaking();
        integratedClient_->getNetworkHandler()->sendPacket(input);
        // BoatPaddleStateC2SPacket on change (Java LEFT/RIGHT_PADDLE_MOVING
        // tracked data): both paddles bite while paddling forward/back or
        // turning; a turn paddles only the side being pulled. Boats only —
        // horses read PlayerInputC2SPacket instead.
        if (riddenBoat) {
            const bool fwd = player_.inputForward() || player_.inputBackward();
            const bool leftPaddle = fwd || player_.inputLeft();
            const bool rightPaddle = fwd || player_.inputRight();
            if (leftPaddle != lastBoatPaddleLeft_ ||
                rightPaddle != lastBoatPaddleRight_) {
                auto paddle = std::make_shared<
                    ::network::packet::c2s::play::BoatPaddleStateC2SPacket>();
                paddle->leftPaddling = leftPaddle;
                paddle->rightPaddling = rightPaddle;
                integratedClient_->getNetworkHandler()->sendPacket(paddle);
                lastBoatPaddleLeft_ = leftPaddle;
                lastBoatPaddleRight_ = rightPaddle;
            }
        }
        // Java: the rider's position IS the vehicle seat — keep the
        // local player (camera, chunk streaming, vitals) glued to it
        // and drop accumulated walk velocity.
        double seatX = 0.0, seatY = 0.0, seatZ = 0.0;
        if (auto* boat = dynamic_cast<entity::BoatEntity*>(riddenVehicle))
            boat->getSeatPosition(seatX, seatY, seatZ);
        else if (auto* horse =
                     dynamic_cast<entity::HorseEntity*>(riddenVehicle))
            horse->getSeatPosition(seatX, seatY, seatZ);
        else { seatX = riddenVehicle->getX(); seatY = riddenVehicle->getY();
               seatZ = riddenVehicle->getZ(); }
        player_.setPosition(seatX, seatY, seatZ);
        player_.resetVelocity();
    } else {
        player_.sendMovementPackets(*integratedClient_);
    }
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
    // {
    //     static int heartbeatTick = 0;
    //     if (++heartbeatTick % 20 == 0) {
    //         ::util::Logger::info("MoveDbg",
    //             "pos=(" + std::to_string(player_.getX()) + "," +
    //             std::to_string(player_.getY()) + "," + std::to_string(player_.getZ()) +
    //             ") onGround=" + (player_.isOnGround() ? "1" : "0") +
    //             " insideSnapshot=" + (playerInsideSnapshot ? "1" : "0") +
    //             " sim=" + (snapshot_ ? "1" : "0") +
    //             " sent=" + std::to_string(player_.movementPacketsSent()));
    //     }
    // }
    // Dimension change first: packets queued behind it belong to the new
    // dimension and must not be filtered against the old one.
    markPhase("level");
    applyDimensionChange();
    chunkManager_->applyBlockUpdates();
    applyEntityDamageUpdates();
    applyEntityPositionUpdates();
    applyEntityVelocityUpdates();
    applyEntityHeadYawUpdates();
    // Java EnderDragonEntity.field_7031 ticks at 20 TPS client-side too —
    // drives the death-beam progress and bounds the corpse animation.
    markPhase("particles");
    fx_.tickDragonDeath();
    markPhase("level");
    applyEntityStatusUpdates();
    applyStatUpdates();
    updateRemotePlayerLimbs();
    applyExplosionUpdates();
    applyParticleUpdates();
    applyWorldEventUpdates();
    chunkManager_->applyChunkUnloadUpdates();
    applyEntitySpawnUpdates();
    applyEntityDespawnUpdates();
    applyEntityVariantUpdates();
    applyEntityBeamTargetUpdates();
    applyEntityEmoteUpdates();
    markPhase("level");
    applyInventorySlotUpdates();
    applyHeldItemUpdate();
    applyDroppedItemSpawnUpdates();
    applyExperienceOrbSpawnUpdates();
    applyItemFrameUpdates();
    applyWorldTimeUpdate();
    applyWeatherUpdates();
    applyPlayerKnockbackUpdates();
    applyBossBarUpdates();
    applyTitleUpdates();
    applyScoreboardUpdates();
    applyAdvancementUpdates();
    markPhase("level");
    applyOpenChestUpdates();
    applyContainerInventoryUpdates();
    applyContainerSlotUpdates();
    applyContainerPropertyUpdates();
    applyContainerCloseUpdates();
    applyOpenCraftingUpdates();
    applyCraftingResultUpdates();
    applyCraftingCursorUpdates();
    markPhase("level");
    applyRemotePlayerSpawns();
    applyPlayerListUpdates();
    applyEquipmentUpdates();
    applyChatMessages();

    // Java ClientPlayerInteractionManager.tick: hold-to-attack repeat and
    // block-breaking progress live in the interaction manager now.
    markPhase("gameMode");
    interactionManager_->tick(uiOpen,
        window_.isMouseButtonDown(GLFW_MOUSE_BUTTON_LEFT));

    // Tick HUD
    markPhase("gui");
    if (inGameHud_) {
        inGameHud_->tick();
    }

    // Java clientTick sections with no JavaStone counterpart yet (texture
    // atlas tick, gameRenderer.tick, animateTick, key-event dispatch) —
    // emitted empty so the profiler tree carries every 1.16 field.
    markPhase("textures");
    markPhase("Keybindings");
    markPhase("gameRenderer");
    markPhase("animateTick");
    markPhase("levelRenderer");
    chunkManager_->tick(player_.getX(), player_.getZ(), clientViewDistance_,
                        gameRenderer_ && gameRenderer_->isMeshPending());
    unloadChunksOutsideViewDistance();
    if (profOpen) profiler.pop();
    } catch (const std::exception& e) {
        if (profOpen) profiler.pop();
        ::util::Logger::error("Tick",
            std::string("phase=") + tickPhase + " threw: " + e.what());
        throw;
    }
}

void InGameScreen::applyChatMessages() {
    std::deque<ChatMessage> messages;
    {
        std::lock_guard<std::mutex> lock(chatMessageQueue_->mutex);
        messages.swap(chatMessageQueue_->messages);
    }
    for (auto& message : messages) {
        prepareChatMessage(message);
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
    // ::util::Logger::info("GameMode", "server set gamemode=" + std::string(gameModes[*gameModeId]) +
    //                      " (id=" + std::to_string(*gameModeId) + ")");
    gameMode_ = gameModes[*gameModeId];
    player_.setGameMode(*gameModeId);
}

void InGameScreen::applyAbilitiesUpdate() {
    // Java ClientPlayerEntity reads abilities.flying from
    // PlayerAbilitiesS2CPacket — the server is authoritative for the
    // flying state (spectator spawns flying; creative toggles sync).
    ChunkLoadQueue::AbilitiesUpdate update;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        if (!chunkLoadQueue_->abilities) return;
        update = *chunkLoadQueue_->abilities;
        chunkLoadQueue_->abilities.reset();
    }
    player_.setCreativeFlying(update.flying && update.allowFlying &&
                              update.creativeMode);
}

void InGameScreen::applyGameWonUpdates() {
    // Java ClientPlayNetworkHandler.onGameStateChange GAME_WON:
    //   value 0 -> PERFORM_RESPAWN + downloading-terrain screen
    //   value 1 -> CreditsScreen; its finish action sends PERFORM_RESPAWN
    // seenCredits is gated server-side, so at most one credits roll
    // ever arrives per player.
    std::deque<float> values;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        values.swap(chunkLoadQueue_->gameWonValues);
    }
    const auto performRespawn = [this]() {
        auto packet =
            std::make_shared<network::packet::c2s::play::ClientCommandC2SPacket>();
        packet->mode =
            network::packet::c2s::play::ClientCommandC2SPacket::Mode::PERFORM_RESPAWN;
        if (integratedClient_ && integratedClient_->getNetworkHandler())
            integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    for (const float value : values) {
        if (value == 0.0f) {
            performRespawn();
        } else if (value == 1.0f && openScreen_) {
            auto self = shared_from_this();
            auto onClose = [this, self, performRespawn]() {
                performRespawn();
                openScreen_(self);
            };
            const std::string playerName =
                gameOptions_.playerName.empty()
                    ? player_.getName() : gameOptions_.playerName;
            openScreen_(std::make_shared<CreditsScreen>(
                true, playerName, assetsRoot_, std::move(onClose)));
        }
        break;   // one game-won event per packet batch is enough
    }
}

void InGameScreen::applyVitalsUpdate() {
    if (!inGameHud_) return;
    // Java: status bars only in survival/adventure; spectator swaps the
    // hotbar for the SpectatorHud bar.
    inGameHud_->setStatusBarsVisible(gameMode_ == "survival" || gameMode_ == "adventure");
    inGameHud_->setSpectator(gameMode_ == "spectator");
    std::optional<ChunkLoadQueue::VitalsUpdate> vitals;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        vitals.swap(chunkLoadQueue_->vitals);
    }
    if (vitals) {
        // Fallback for the self damage flash: protocols/servers that don't
        // send EntityStatus for the local player still drop health here.
        if (vitals->health < playerHealth_ - 0.001f) {
            player_.triggerHurt();
            // Java DAMAGE_TAKEN stores damage*10 (DIVIDE_BY_TEN formatter).
            stat::recordCustom("minecraft:damage_taken",
                static_cast<int>(std::lround((playerHealth_ - vitals->health) * 10.0f)));
        }
        inGameHud_->setVitals(vitals->health, vitals->food, vitals->saturation, vitals->air);
        playerHealth_ = vitals->health;
        player_.setFoodLevel(vitals->food);
    }
}

void InGameScreen::applyExperienceUpdate() {
    if (!inGameHud_) return;
    std::optional<ChunkLoadQueue::ExperienceUpdate> xp;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        xp.swap(chunkLoadQueue_->experience);
    }
    if (xp) {
        inGameHud_->setExperience(xp->progress, xp->level, xp->total);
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
        const float healthBefore = (*animal)->getHealth();
        // Java keeps the dead dragon tracked for its whole 200-tick
        // updatePostDeath sequence (rise/spin/beams/XP) — the corpse is
        // only removed by the despawn packet. Marking it dead here would
        // erase it from passiveAnimals_ on the next sweep, killing the
        // animation instantly, so hold it alive until then.
        bool corpseLinger = false;
        if (update.dead) {
            if (const auto* t = (*animal)->getType();
                t && t->identifier == "minecraft:ender_dragon")
                corpseLinger = true;
        }
        (*animal)->applyServerHit(
            corpseLinger ? std::max(update.health, 0.01f) : update.health,
            corpseLinger ? false : update.dead,
            update.x, update.y, update.z,
            update.velocityX, update.velocityY, update.velocityZ);
        // Java sends ParticleS2CPacket for hit feedback: crits burst
        // critical-hit sprites, every damaging hit shows the damage
        // indicator above the target.
        if (update.critical) {
            ClientFx::ParticleParams none;
            fx_.spawnParticlePacket(6, false, update.x, update.y + 1.0,
                                    update.z, 0.3f, 0.3f, 0.3f, 0.1f, 8, none);
        } else if (!corpseLinger) {
            ClientFx::ParticleParams none;
            fx_.spawnParticlePacket(7, false, update.x, update.y + 1.0,
                                    update.z, 0.2f, 0.2f, 0.2f, 0.05f, 2, none);
        }
        (*animal)->setBurnTicks(update.fireTicks);
        // Attribute damage/kills to the local player when the server reports
        // a hit within 10s of our attack (Java's ServerStatHandler window).
        const auto attackIt = recentAttacks_.find(update.entityId);
        const bool playerHit = attackIt != recentAttacks_.end() &&
            std::chrono::steady_clock::now() - attackIt->second <
                std::chrono::seconds(10);
        if (playerHit) {
            const float dealt = healthBefore - (*animal)->getHealth();
            if (dealt > 0.0f) {
                stat::recordCustom("minecraft:damage_dealt",
                    static_cast<int>(std::lround(dealt * 10.0f)));
            }
            if (update.dead) {
                if (const auto* type = (*animal)->getType()) {
                    stat::record("killed", type->identifier);
                    if (type->category == entity::EntityTypeDefinition::Category::Monster)
                        stat::recordCustom("minecraft:mob_kills");
                }
            }
        }
        if (update.sprintKnockback) player_.applySuccessfulSprintAttack();
        // const std::string feedback = update.dead
        //     ? std::string("The ") + animalName(**animal) + " died."
        //     : std::string(update.critical ? "Critical hit: " : update.strong ? "Strong hit: " : "Hit ") +
        //         animalName(**animal) + " (" +
        //         std::to_string(static_cast<int>(update.health)) + "/" +
        //         std::to_string(static_cast<int>((*animal)->getMaxHealth())) + ")";
        // ChatMessage feedbackMessage;
        // feedbackMessage.text = feedback;
        // chatMessages_.push_back(std::move(feedbackMessage));
        // if (chatMessages_.size() > 10) chatMessages_.erase(chatMessages_.begin());
        // ::util::Logger::info("Combat", feedback);
    }
}

void InGameScreen::applyEntityPositionUpdates() {
    std::deque<ChunkLoadQueue::EntityPositionUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityPositionUpdates);
    }
    if (!updates.empty()) receivedEntityPositions_ = true;
    // Item ids live in a dedicated range — a blast can put hundreds of
    // position packets through here per tick, so resolve them through a
    // map built once instead of an O(items) scan per packet.
    std::unordered_map<std::int32_t, entity::ItemEntity*> itemById;
    bool itemMapBuilt = false;
    auto findItem = [&](std::int32_t id) -> entity::ItemEntity* {
        if (!itemMapBuilt) {
            itemMapBuilt = true;
            itemById.reserve(droppedItems_.size() * 2);
            for (const auto& candidate : droppedItems_)
                if (candidate) itemById[candidate->getId()] = candidate.get();
        }
        const auto it = itemById.find(id);
        return it == itemById.end() ? nullptr : it->second;
    };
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
        // Experience orbs: dedicated id range (server kExperienceOrbIdBase =
        // 1.5e9) inside the animal band — check before the animal lookup.
        if (update.entityId >= 1500000000 && update.entityId < 1600000000) {
            fx_.moveOrb(update.entityId, update.x, update.y, update.z);
            continue;
        }
        // Dropped item entities share EntityPositionS2CPacket with ids in a
        // separate range (server kDroppedItemIdBase = 1,000,000). Passive
        // animal ids start at 1,000,000,000 — the upper bound keeps their
        // position updates out of the item branch, otherwise animalNetTargets_
        // stays empty and the raycast freshness filter rejects every animal.
        if (update.entityId >= 1000000 && update.entityId < 1000000000) {
            if (entity::ItemEntity* item = findItem(update.entityId)) {
                // Ease toward the server position like animals do — items
                // fall continuously, so per-tick teleports look steppy.
                // Genuine teleports (>8 blocks) snap immediately.
                const double dx = update.x - item->getX();
                const double dy = update.y - item->getY();
                const double dz = update.z - item->getZ();
                if (dx * dx + dy * dy + dz * dz > 64.0) {
                    item->setPosition(update.x, update.y, update.z);
                    itemNetTargets_.erase(update.entityId);
                } else {
                    auto& target = itemNetTargets_[update.entityId];
                    target.x = update.x; target.y = update.y; target.z = update.z;
                }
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
        (*animal)->setSwellProgress(update.swell);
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
            // Java LivingEntity.addVelocity (riptide trident) adds to the
            // simulated velocity; everything else replaces it.
            if (update.additive) {
                player_.addVelocity(update.x, update.y, update.z);
            } else {
                player_.setVelocityClient(update.x, update.y, update.z);
            }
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
            continue;
        }
        pendingEntityVelocities_[update.entityId] =
            {update.x, update.y, update.z};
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

void InGameScreen::applyEntityStatusUpdates() {
    std::deque<ChunkLoadQueue::EntityStatusUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityStatusUpdates);
    }
    // Java LivingEntity.handleStatus: statuses 2 (generic hurt), 33 (thorns),
    // 36 (drown), 37 (burning) and 44 (sweet berry bush) set hurtTime = 10,
    // which LivingEntityRenderer turns into the red damage flash. Status 35
    // is the totem of undying pop — golden spark burst + used stat.
    for (const auto& update : updates) {
        if (update.status == 35 &&
            (update.entityId == ownEntityId_ ||
             (ownEntityId_ < 0 && update.entityId == player_.getId()))) {
            fx_.spawnTotemParticles(player_.getX(), player_.getY() + 0.9,
                                    player_.getZ());
            stat::record("used", "minecraft:totem_of_undying");
            continue;
        }
        // Private dragon statuses: 200 = explosion-emitter burst (dying
        // dive particles + the 180-200 post-death window), 201 = death
        // animation start (death beams + client-side deathTime counter).
        if (update.status == 200 || update.status == 201) {
            const auto dragon = std::find_if(passiveAnimals_.begin(),
                passiveAnimals_.end(), [&](const auto& a) {
                    return a && a->getId() == update.entityId; });
            if (dragon == passiveAnimals_.end() || !*dragon) continue;
            if (update.status == 201) {
                fx_.startDragonDeath(update.entityId);
                continue;
            }
            // Java EXPLOSION_EMITTER: one expanding blast at a random
            // offset around the dragon's head.
            fx_.spawnEmitterBlast((*dragon)->getX(), (*dragon)->getY(),
                                  (*dragon)->getZ());
            continue;
        }
        switch (update.status) {
            case 2: case 33: case 36: case 37: case 44: break;
            default: continue;
        }
        const auto remote = remotePlayers_.find(update.entityId);
        if (remote != remotePlayers_.end()) {
            remote->second.hurtTime = 10;
            continue;
        }
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& candidate) {
                return candidate && candidate->getId() == update.entityId;
            });
        if (animal != passiveAnimals_.end()) {
            (*animal)->triggerHurtFlash();
            continue;
        }
        if (update.entityId == ownEntityId_ ||
            (ownEntityId_ < 0 && update.entityId == player_.getId())) {
            player_.triggerHurt();
        }
    }
}

void InGameScreen::applyStatUpdates() {
    std::deque<network::packet::s2c::play::StatisticsS2CPacket::Entry> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->statUpdates);
    }
    // Server-reported stats are authoritative — Java's StatHandler replaces
    // the stored value rather than accumulating it.
    for (const auto& entry : updates)
        stat::handler().set(entry.type, entry.value, entry.count);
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
        player_.addVelocity(update.velX, update.velY, update.velZ);
        fx_.spawnExplosionParticles(update.x, update.y, update.z, update.radius);

        // Java clients run the same Explosion entity pass on their
        // tracked copies: dropped items take the damage roll against
        // their 5 HP (nether_star exempt) and always receive the
        // knockback. Simulating it locally keeps items from hanging
        // mid-air as ghosts while server updates are out of range.
        const double blastRadius = static_cast<double>(update.radius) * 2.0;
        if (blastRadius <= 0.0) continue;
        // Exposure raycast through the client snapshot — same math as
        // the server's, against the same world data. Unsnapshot cells
        // count as air (exposed), matching an open blast like the End.
        const auto exposure = [&](double tx, double ty, double tz) {
            const double ex = tx - update.x;
            const double ey = ty - update.y;
            const double ez = tz - update.z;
            const double dist = std::sqrt(ex * ex + ey * ey + ez * ez);
            if (dist < 1.0e-4) return 1.0;
            const int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.25)));
            for (int i = 1; i < steps; ++i) {
                const double t = static_cast<double>(i) / steps;
                const int bx = static_cast<int>(std::floor(update.x + ex * t));
                const int by = static_cast<int>(std::floor(update.y + ey * t));
                const int bz = static_cast<int>(std::floor(update.z + ez * t));
                if (clientWorld_ &&
                    clientWorld_->isRaycastBlocking(bx, by, bz))
                    return 0.0;
            }
            return 1.0;
        };
        std::vector<int> deadItemIds;
        for (const auto& itemPtr : droppedItems_) {
            if (!itemPtr || itemPtr->isEnderEye() ||
                itemPtr->isThrownProjectile()) continue;
            const double ix = itemPtr->getX();
            const double iy = itemPtr->getY();
            const double iz = itemPtr->getZ();
            const double edx = ix - update.x;
            const double ey = iy - update.y;
            const double edz = iz - update.z;
            const double dist = std::sqrt(edx * edx + ey * ey + edz * edz);
            const double norm = dist / blastRadius;
            if (norm > 1.0) continue;
            const double ad = (1.0 - norm) * exposure(ix, iy, iz);
            if (ad <= 0.0) continue;
            if (dist > 1.0e-4) {
                const double inv = 1.0 / dist;
                itemPtr->setVelocity(
                    itemPtr->getVelocityX() + edx * inv * ad,
                    itemPtr->getVelocityY() + ey * inv * ad,
                    itemPtr->getVelocityZ() + edz * inv * ad);
            }
            const int damage = static_cast<int>(
                ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
            const auto* itemDef =
                inventory::ItemRegistry::byId(itemPtr->getItemId());
            const bool netherStar = itemDef &&
                itemDef->identifier == "minecraft:nether_star";
            if (!netherStar)
                itemPtr->setHealth(itemPtr->getHealth() - damage);
            if (itemPtr->getHealth() <= 0)
                deadItemIds.push_back(itemPtr->getId());
        }
        if (!deadItemIds.empty()) {
            droppedItems_.erase(std::remove_if(droppedItems_.begin(),
                droppedItems_.end(), [&](const auto& item) {
                    return !item || std::find(deadItemIds.begin(),
                                              deadItemIds.end(),
                                              item->getId()) != deadItemIds.end();
                }), droppedItems_.end());
            for (const int id : deadItemIds) itemNetTargets_.erase(id);
        }
    }
}

void InGameScreen::applyParticleUpdates() {
    std::deque<network::packet::s2c::play::ParticleS2CPacket> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->particleUpdates);
    }
    // Java ClientPlayNetworkHandler.onParticle -> ClientFx spawn.
    for (const auto& packet : updates) {
        ClientFx::ParticleParams params;
        params.blockStateId = packet.params.blockStateId;
        params.dustR = packet.params.dustR;
        params.dustG = packet.params.dustG;
        params.dustB = packet.params.dustB;
        params.dustScale = packet.params.dustScale;
        params.itemId = packet.params.itemId;
        params.itemCount = packet.params.itemCount;
        fx_.spawnParticlePacket(packet.particleType, packet.longDistance,
                                packet.x, packet.y, packet.z,
                                packet.offsetX, packet.offsetY, packet.offsetZ,
                                packet.speed, static_cast<int>(packet.count),
                                params);
    }
}

void InGameScreen::applyWorldEventUpdates() {
    std::deque<network::packet::s2c::play::WorldEventS2CPacket> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->worldEventUpdates);
    }
    for (const auto& packet : updates) {
        fx_.spawnWorldEvent(packet.eventId, packet.x, packet.y, packet.z,
                            packet.data, packet.global);
    }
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
        } else if (typeDef && typeDef->identifier == "minecraft:item_frame") {
            // Java ItemFrameEntity — facing comes from the spawn yaw/pitch
            // (yaw = horizontalIndex*90, pitch = +-90 for floor/ceiling).
            auto frame = std::make_shared<entity::ItemFrameEntity>(
                update.kind, update.entityId, update.x, update.y, update.z);
            frame->setFacingFromAngles(
                static_cast<float>(update.yaw) * (360.0f / 256.0f),
                static_cast<float>(update.pitch) * (360.0f / 256.0f));
            animal = std::move(frame);
        } else if (typeDef && typeDef->identifier == "minecraft:boat") {
            // Java BoatEntity — passenger vehicle; the wood variant
            // (EntityVariantS2CPacket) selects the hull texture. Spawn
            // yaw arrives byte-scaled (yaw*256/360) like other entities.
            auto boat = std::make_shared<entity::BoatEntity>(
                update.kind, update.entityId, update.x, update.y, update.z);
            boat->setRotation(static_cast<float>(update.yaw) * (360.0f / 256.0f),
                              static_cast<float>(update.pitch) * (360.0f / 256.0f));
            animal = std::move(boat);
        } else if (typeDef &&
                   (typeDef->identifier == "minecraft:horse" ||
                    typeDef->identifier == "minecraft:donkey" ||
                    typeDef->identifier == "minecraft:mule" ||
                    typeDef->identifier == "minecraft:llama" ||
                    typeDef->identifier == "minecraft:trader_llama" ||
                    typeDef->identifier == "minecraft:skeleton_horse" ||
                    typeDef->identifier == "minecraft:zombie_horse")) {
            // Java HorseEntity family — rideable; the variant string
            // carries colour/markings/saddle/armor to the renderer.
            auto horse = std::make_shared<entity::HorseEntity>(
                update.kind, update.entityId, update.x, update.y, update.z);
            horse->setRotation(static_cast<float>(update.yaw) * (360.0f / 256.0f),
                               static_cast<float>(update.pitch) * (360.0f / 256.0f));
            animal = std::move(horse);
        } else {
            animal = std::make_shared<entity::PassiveAnimalEntity>(
                update.kind, update.entityId, update.x, update.y, update.z);
        }
        animal->setBurnDamageEnabled(false);
        // A variant packet that beat the spawn applies now (villager
        // profession skin).
        if (const auto variantIt = pendingEntityVariants_.find(update.entityId);
            variantIt != pendingEntityVariants_.end()) {
            animal->setVariant(variantIt->second);
            // Slime/magma_cube variant is the mob size ("1".."4");
            // setMobSize ignores it for every other type. Guarded to
            // those types — a horse variant ("3/2/1/0") would otherwise
            // parse as size 3 and triple the model.
            if (const auto* vt = animal->getType();
                vt && (vt->identifier == "minecraft:slime" ||
                       vt->identifier == "minecraft:magma_cube")) {
                try { animal->setMobSize(std::stoi(variantIt->second)); }
                catch (...) {}
            }
            pendingEntityVariants_.erase(variantIt);
        }
        // Boat wood type drives the hull texture (renderer reads
        // getVariant); setBoatType keeps the entity state in sync.
        if (auto* boat = dynamic_cast<entity::BoatEntity*>(animal.get())) {
            if (!animal->getVariant().empty())
                boat->setBoatType(animal->getVariant());
        }
        if (auto* horse = dynamic_cast<entity::HorseEntity*>(animal.get()))
            horse->parseVariantFields();
        // A beam-target packet that beat the spawn applies now
        // (EndCrystalEntity only — the dragon respawn sequence).
        if (const auto beamIt = pendingBeamTargets_.find(update.entityId);
            beamIt != pendingBeamTargets_.end()) {
            if (auto* crystal =
                    dynamic_cast<entity::EndCrystalEntity*>(animal.get())) {
                if (beamIt->second[0])
                    crystal->setBeamTarget(beamIt->second[1], beamIt->second[2],
                                           beamIt->second[3]);
                else
                    crystal->clearBeamTarget();
            }
            pendingBeamTargets_.erase(beamIt);
        }
        if (const auto velocity =
                pendingEntityVelocities_.find(update.entityId);
            velocity != pendingEntityVelocities_.end()) {
            animal->setVelocity(velocity->second[0], velocity->second[1],
                                velocity->second[2]);
            pendingEntityVelocities_.erase(velocity);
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

void InGameScreen::applyEntityVariantUpdates() {
    std::deque<ChunkLoadQueue::EntityVariantUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityVariantUpdates);
    }
    for (const auto& update : updates) {
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& candidate) {
                return candidate && candidate->getId() == update.entityId;
            });
        if (animal != passiveAnimals_.end()) {
            (*animal)->setVariant(update.variant);
            if (const auto* vt = (*animal)->getType();
                vt && (vt->identifier == "minecraft:slime" ||
                       vt->identifier == "minecraft:magma_cube")) {
                try { (*animal)->setMobSize(std::stoi(update.variant)); }
                catch (...) {}
            }
            if (auto* boat =
                    dynamic_cast<entity::BoatEntity*>((*animal).get()))
                boat->setBoatType(update.variant);
            if (auto* horse =
                    dynamic_cast<entity::HorseEntity*>((*animal).get()))
                horse->parseVariantFields();
        } else {
            // Spawn packet hasn't been applied yet — hold the variant so
            // the skin is right from the first rendered frame.
            pendingEntityVariants_[update.entityId] = update.variant;
        }
    }
}

void InGameScreen::applyEntityBeamTargetUpdates() {
    std::deque<ChunkLoadQueue::EntityBeamTargetUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityBeamTargetUpdates);
    }
    for (const auto& update : updates) {
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& candidate) {
                return candidate && candidate->getId() == update.entityId;
            });
        if (animal != passiveAnimals_.end()) {
            if (auto* crystal =
                    dynamic_cast<entity::EndCrystalEntity*>((*animal).get())) {
                if (update.has) crystal->setBeamTarget(update.x, update.y, update.z);
                else crystal->clearBeamTarget();
            }
        } else {
            // Spawn packet hasn't been applied yet — hold the target so
            // the beam is right from the first rendered frame.
            pendingBeamTargets_[update.entityId] =
                {update.has ? 1 : 0, update.x, update.y, update.z};
        }
    }
}

void InGameScreen::applyEntityEmoteUpdates() {
    std::deque<ChunkLoadQueue::EntityEmoteUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->entityEmoteUpdates);
    }
    for (const auto& update : updates) {
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& candidate) {
                return candidate && candidate->getId() == update.entityId;
            });
        if (animal != passiveAnimals_.end())
            (*animal)->triggerEmote(update.emote);
    }
}

void InGameScreen::applyEntityDespawnUpdates() {
    std::deque<int> ids;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        ids.swap(chunkLoadQueue_->entityDespawnIds);
    }
    // Despawn bursts (a settling blast merges hundreds of stacks) would
    // otherwise scan droppedItems_ once per id — collect into a set and
    // sweep once.
    std::unordered_set<std::int32_t> despawnedIds(ids.begin(), ids.end());
    for (const int id : ids) {
        // Java StatType.PICKED_UP fires when an item entity is collected;
        // the server despawns it on pickup. Only count nearby despawns —
        // chunk unload also despawns distant items.
        const auto itemIt = std::find_if(droppedItems_.begin(), droppedItems_.end(),
            [&](const auto& item) { return item && item->getId() == id; });
        if (itemIt != droppedItems_.end()) {
            const double dx = (*itemIt)->getX() - player_.getX();
            const double dy = (*itemIt)->getY() - player_.getY();
            const double dz = (*itemIt)->getZ() - player_.getZ();
            if (dx * dx + dy * dy + dz * dz < 16.0) {
                if (const auto* def = inventory::ItemRegistry::byId((*itemIt)->getItemId()))
                    stat::record("picked_up", def->identifier, (*itemIt)->getCount());
            }
        }
        serverSpawnedAnimalIds_.erase(id);
        animalNetTargets_.erase(id);
        itemNetTargets_.erase(id);
        pendingEntityVariants_.erase(id);
        pendingBeamTargets_.erase(id);
        pendingEntityVelocities_.erase(id);
        remotePlayers_.erase(id);
        pendingEquipment_.erase(id);
    }
    passiveAnimals_.erase(std::remove_if(passiveAnimals_.begin(), passiveAnimals_.end(),
        [&](const auto& animal) { return !animal || despawnedIds.count(animal->getId()); }),
        passiveAnimals_.end());
    droppedItems_.erase(std::remove_if(droppedItems_.begin(), droppedItems_.end(),
        [&](const auto& item) { return !item || despawnedIds.count(item->getId()); }),
        droppedItems_.end());
    fx_.removeOrbs(despawnedIds);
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
                    player.armor[slot - 2] = Render::resolveArmorPiece(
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
        if (update.action == 1) { // UPDATE_GAME_MODE
            if (auto it = playerList_.find(update.uuidHex); it != playerList_.end())
                it->second.gameMode = update.gameMode;
            continue;
        }
        if (update.action == 2) { // UPDATE_LATENCY
            if (auto it = playerList_.find(update.uuidHex); it != playerList_.end())
                it->second.latency = update.latency;
            continue;
        }
        if (update.action == 3) continue; // UPDATE_DISPLAY_NAME (JSON dropped upstream)
        auto& entry = playerList_[update.uuidHex];
        if (update.action == 0) { // ADD_PLAYER
            if (!update.name.empty()) entry.name = update.name;
            if (!update.skinUrl.empty()) entry.skinUrl = update.skinUrl;
            if (update.gameMode >= 0) entry.gameMode = update.gameMode;
            entry.latency = update.latency;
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
        // Java LivingEntity.tick: hurtTime counts down once per tick.
        if (player.hurtTime > 0) --player.hurtTime;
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
                Render::resolveArmorPiece(update.itemId, update.slot, update.tintColor);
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
    const std::filesystem::path dir = std::filesystem::current_path() / "javastone" / "skins";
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
        // Pseudo indices 41-45 are the player container's 2x2 crafting grid
        // (41 = result, 42-45 = grid) — they live outside PlayerInventory.
        if (update.slot >= inventory::PlayerInventory::SLOT_COUNT &&
            update.slot < inventory::PlayerInventory::SLOT_COUNT + 5) {
            if (update.slot == inventory::PlayerInventory::SLOT_COUNT) {
                playerCraftState_.result = update.stack;
            } else {
                playerCraftState_.grid[static_cast<std::size_t>(
                    update.slot - inventory::PlayerInventory::SLOT_COUNT - 1)] = update.stack;
            }
            continue;
        }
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
    // Merge/count updates arrive per stack per tick — resolve through a
    // map built once instead of an O(items) scan per packet.
    std::unordered_map<std::int32_t, entity::ItemEntity*> itemById;
    itemById.reserve(droppedItems_.size() * 2);
    for (const auto& candidate : droppedItems_)
        if (candidate) itemById[candidate->getId()] = candidate.get();
    for (const auto& update : updates) {
        if (update.dimension != dimension_) {
            std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
            if (chunkLoadQueue_->heldDroppedItemSpawns.size() < 512)
                chunkLoadQueue_->heldDroppedItemSpawns.push_back(update);
            continue;
        }
        const auto existingIt = itemById.find(update.entityId);
        if (existingIt != itemById.end()) {
            entity::ItemEntity* existing = existingIt->second;
            existing->setCount(update.count);
            // Route position changes through the net target so merge
            // updates ease like EntityPositionS2CPacket instead of
            // teleporting every tick.
            const double dx = update.x - existing->getX();
            const double dy = update.y - existing->getY();
            const double dz = update.z - existing->getZ();
            if (dx * dx + dy * dy + dz * dz > 64.0) {
                existing->setPosition(update.x, update.y, update.z);
                itemNetTargets_.erase(update.entityId);
            } else {
                auto& target = itemNetTargets_[update.entityId];
                target.x = update.x; target.y = update.y; target.z = update.z;
            }
        } else {
            auto item = std::make_shared<entity::ItemEntity>(
                update.entityId, update.itemId, update.count,
                update.x, update.y, update.z);
            if (const auto velocity =
                    pendingEntityVelocities_.find(update.entityId);
                velocity != pendingEntityVelocities_.end()) {
                item->setVelocity(velocity->second[0], velocity->second[1],
                                  velocity->second[2]);
                pendingEntityVelocities_.erase(velocity);
            }
            itemById[item->getId()] = item.get();
            droppedItems_.push_back(std::move(item));
        }
    }
}

void InGameScreen::applyExperienceOrbSpawnUpdates() {
    std::deque<ChunkLoadQueue::ExperienceOrbSpawnUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->experienceOrbSpawns);
    }
    for (const auto& update : updates) {
        // Duplicate spawn (respawn edge cases) — refresh position/value.
        fx_.upsertOrb(update.entityId, update.x, update.y, update.z,
                      update.xpValue);
    }
}

void InGameScreen::applyItemFrameUpdates() {
    std::deque<ChunkLoadQueue::ItemFrameUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->itemFrameUpdates);
        // Retry updates whose frame hasn't spawned yet (tracker updates can
        // arrive a tick before the spawn packet is applied).
        for (auto& pending : pendingItemFrameUpdates_) updates.push_back(pending);
        pendingItemFrameUpdates_.clear();
    }
    for (const auto& update : updates) {
        const auto animal = std::find_if(passiveAnimals_.begin(), passiveAnimals_.end(),
            [&](const auto& a) { return a && a->getId() == update.entityId; });
        entity::PassiveAnimalEntity* raw =
            animal != passiveAnimals_.end() ? (*animal).get() : nullptr;
        auto* frame = dynamic_cast<entity::ItemFrameEntity*>(raw);
        if (!frame) {
            // Frame not spawned (or wrong dimension) — retry next tick.
            if (pendingItemFrameUpdates_.size() < 512)
                pendingItemFrameUpdates_.push_back(update);
            continue;
        }
        if (update.itemId >= 0) {
            if (update.itemId == 0 || update.count <= 0) {
                frame->clearHeldItem();
            } else {
                frame->setHeldItem(update.itemId, update.count, update.mapId);
            }
        }
        if (update.rotation >= 0) frame->setRotation(update.rotation);
    }
}

void InGameScreen::applyWorldTimeUpdate() {
    std::optional<double> timeOfDay;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        timeOfDay = chunkLoadQueue_->worldTimeOfDay;
        chunkLoadQueue_->worldTimeOfDay.reset();
    }
    if (timeOfDay) {
        // Sleeping skips the rest of the night in one update — a forward
        // jump of thousands of ticks (normal advance is +1/tick) means a
        // bed was used; show the sleep overlay. Only the integrated
        // server produces such jumps on purpose: remote servers re-sync
        // time constantly and any drift vs the free-running local clock
        // would look like a fake sleep.
        // const bool integrated = integratedClient_ &&
        //     integratedClient_->getNetworkHandler() &&
        //     !integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol();
        // Sleep always lands at ~06:00 (timeOfDay near 0/24000 wrap), so
        // on remote servers only trust jumps that actually arrive at
        // morning — drift corrections land at arbitrary times.
        // const bool plausibleSleep = integrated || *timeOfDay < 1500.0;
        // if (plausibleSleep && worldTimeSeen_) {
        //     const double delta = std::fmod(
        //         *timeOfDay - worldTimeTicks_ + 24000.0, 24000.0);
        //     if (delta > 4000.0) sleepOverlayTicks_ = 0.0;
        // }
        worldTimeTotal_ = *timeOfDay;
        double t = std::fmod(*timeOfDay, 24000.0);
        if (t < 0.0) t += 24000.0;
        worldTimeTicks_ = t;
        worldTimeSeen_ = true;
    }
}

void InGameScreen::applyWeatherUpdates() {
    std::deque<std::pair<int, float>> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->weatherUpdates);
    }
    for (const auto& [reason, value] : updates) {
        // Java onGameStateChange + ServerWorld.tickWeather: reasons 1/2 are
        // the raining on/off edges; 7/8 stream the live rain/thunder
        // gradients every tick while they ease (0.01/tick on the server).
        // Store the streamed value directly so the fade is server-paced.
        if (reason == 1) rainTarget_ = 1.0f;
        else if (reason == 2) rainTarget_ = 0.0f;
        else if (reason == 7) {
            rainLevel_ = std::clamp(value, 0.0f, 1.0f);
            rainTarget_ = rainLevel_;
        } else if (reason == 8) {
            thunderLevel_ = std::clamp(value, 0.0f, 1.0f);
            thunderTarget_ = thunderLevel_;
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
    if (!screen) {
        // Private protocol: with no crafting table open the result belongs
        // to the player inventory's 2x2 grid.
        for (const auto& update : updates) playerCraftState_.result = update.result;
        return;
    }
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

void InGameScreen::drainScreenSync() {
    applyInventorySlotUpdates();
    applyHeldItemUpdate();
    applyOpenChestUpdates();
    applyContainerInventoryUpdates();
    applyContainerSlotUpdates();
    applyContainerPropertyUpdates();
    applyContainerCloseUpdates();
    applyOpenCraftingUpdates();
    applyCraftingResultUpdates();
    applyCraftingCursorUpdates();
    applyMerchantUpdates();
    applyEnchantUpdates();
    applyOpenBookUpdates();
}

void InGameScreen::applyMerchantUpdates() {
    std::deque<ChunkLoadQueue::MerchantUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->merchantUpdates);
    }
    for (const auto& update : updates) {
        // Java MerchantScreenHandler: while the screen is open the server
        // resends the offer list after every trade/level-up.
        if (auto screen = merchantScreen_.lock()) {
            screen->setOffers(update.title, update.level, update.experience,
                              update.offers);
        } else {
            openMerchantScreen(update);
        }
    }
}

void InGameScreen::applyEnchantUpdates() {
    std::deque<ChunkLoadQueue::EnchantUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->enchantUpdates);
    }
    for (const auto& update : updates) {
        // Java EnchantingTableContainer.sendContentUpdates: the server
        // resends item/lapis/offers whenever a container slot changes.
        if (auto screen = enchantScreen_.lock()) {
            screen->setState(update.packet);
        } else {
            openEnchantScreen(update);
        }
    }
}

void InGameScreen::applyOpenBookUpdates() {
    std::deque<ChunkLoadQueue::OpenBookUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->openBookUpdates);
    }
    for (const auto& update : updates) {
        // Java ClientPlayNetworkHandler.onOpenWrittenBook: only opens
        // when the hand actually holds a written_book.
        if (!playerInventory_) continue;
        const inventory::ItemStack stack = update.hand == 0
            ? playerInventory_->getMainHandStack()
            : playerInventory_->getSlotByIndex(
                inventory::PlayerInventory::OFFHAND_INDEX);
        const auto* def = stack.isEmpty()
            ? nullptr : inventory::ItemRegistry::byId(stack.item);
        if (def && def->identifier == "minecraft:written_book") {
            openWrittenBookScreen(update.hand);
        }
    }
}

void InGameScreen::openBookEditScreen(const inventory::ItemStack& book,
                                      int hand) {
    // Java ClientPlayerEntity.openEditBookScreen: only writable_book
    // opens the editor.
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    const auto* def = inventory::ItemRegistry::byId(book.item);
    if (!def || def->identifier != "minecraft:writable_book") return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    auto onBookUpdate =
        [this](const inventory::ItemStack& updated, bool signedBook,
               int updateHand) {
            if (!integratedClient_) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::BookUpdateC2SPacket>();
            packet->book = updated;
            packet->signedBook = signedBook;
            packet->hand = updateHand;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
    auto onClose = [this, self]() { openScreen_(self); };

    const std::string playerName =
        gameOptions_.playerName.empty()
            ? player_.getName() : gameOptions_.playerName;
    openScreen_(std::make_shared<
        Client::Gui::Screens::InGame::BookEditScreen>(
            "Edit Book", book, hand, playerName,
            std::move(onBookUpdate), std::move(onClose)));
}

void InGameScreen::openWrittenBookScreen(int hand) {
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    const inventory::ItemStack stack = hand == 0
        ? playerInventory_->getMainHandStack()
        : playerInventory_->getSlotByIndex(
            inventory::PlayerInventory::OFFHAND_INDEX);
    if (stack.isEmpty()) return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    auto onClose = [this, self]() { openScreen_(self); };
    openScreen_(std::make_shared<
        Client::Gui::Screens::InGame::BookScreen>(stack, std::move(onClose)));
}

void InGameScreen::openEnchantScreen(
    const ChunkLoadQueue::EnchantUpdate& update) {
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    auto onEnchantSlot = [this](int slot, const inventory::ItemStack& stack) {
        if (slot < 0 || slot > 1 || !integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::SetEnchantingSlotC2SPacket>();
        packet->slot = slot;
        packet->stack = stack;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    auto onEnchant = [this](int buttonIndex) {
        if (!integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::EnchantItemC2SPacket>();
        packet->buttonIndex = buttonIndex;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    auto onInvSlot = [this](int slot, const inventory::ItemStack& stack) {
        if (slot < 0 || slot >= inventory::PlayerInventory::MAIN_SIZE ||
            !integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::SetInventorySlotC2SPacket>();
        packet->slot = slot;
        packet->stack = stack;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    auto onDropStack = [this](const inventory::ItemStack& stack) {
        if (stack.isEmpty() || !integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::DropItemStackC2SPacket>();
        packet->stack = stack;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    auto onClose = [this, self]() {
        // Java ClientPlayerEntity.closeContainer: GuiClose makes the
        // server return the enchanting slots' contents.
        if (integratedClient_) {
            auto closePacket = std::make_shared<
                network::packet::c2s::play::CloseContainerC2SPacket>();
            closePacket->syncId = containerSyncId_ >= 0 ? containerSyncId_ : 0;
            integratedClient_->getNetworkHandler()->sendPacket(closePacket);
        }
        enchantScreen_.reset();
        openScreen_(self);
    };

    auto screen = std::make_shared<
        Client::Gui::Screens::InGame::EnchantScreen>(
            "Enchant", playerInventory_, std::move(onEnchantSlot),
            std::move(onEnchant), std::move(onInvSlot),
            std::move(onDropStack), std::move(onClose));
    screen->setState(update.packet);
    enchantScreen_ = screen;
    openScreen_(screen);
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
        if (integratedClient_) {
            auto closePacket = std::make_shared<
                network::packet::c2s::play::CloseContainerC2SPacket>();
            closePacket->syncId = containerSyncId_ >= 0 ? containerSyncId_ : 0;
            integratedClient_->getNetworkHandler()->sendPacket(closePacket);
        }
        chestScreen_.reset();
        furnaceScreen_.reset();
        anvilScreen_.reset();
        brewingScreen_.reset();
        hopperScreen_.reset();
        containerScreen_.reset();
        containerSyncId_ = -1;
        openScreen_(self);
    };

    // Private protocol only: cursor/Q drops become DropItemStack packets;
    // on the Java protocol the server tracks the cursor via ClickWindow.
    auto onDropStack =
        Client::Gui::Screens::InGame::AbstractInventoryScreen::DropStackCallback();
    if (!remoteJava) {
        onDropStack = [this](const inventory::ItemStack& stack) {
            if (stack.isEmpty() || !integratedClient_) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::DropItemStackC2SPacket>();
            packet->stack = stack;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
    }

    if (remoteJava) {
        // Java protocol: clicks are sent as ClickWindow transactions; the
        // screen still predicts locally and the server corrects via
        // ContainerSlotUpdate/Inventory syncs.
        auto onSlotClick = [this](int windowSlot, int button, int actionType,
                                  const inventory::ItemStack& carried) {
            if (!integratedClient_ || windowSlot < -999) return;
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

        // Route by Registry.CONTAINER id: crafting table and the furnace
        // family get their dedicated screens; everything else is a chest.
        if (update.containerType == 11) { // crafting
            ChunkLoadQueue::OpenCraftingUpdate craft;
            craft.grid = {};
            craft.result = update.items.empty()
                ? inventory::ItemStack() : update.items[0];
            for (int i = 0; i < 9 && i + 1 < static_cast<int>(update.items.size()); ++i)
                craft.grid[static_cast<std::size_t>(i)] = update.items[i + 1];
            // containerSyncId_ was set above; openCraftingScreen builds the
            // remoteJava callbacks (ClickWindow on the table's sync id).
            openCraftingScreen(craft);
            containerScreen_ = craftingScreen_;
            return;
        }
        if (update.containerType == 9 || update.containerType == 13 ||
            update.containerType == 20) { // blast_furnace / furnace / smoker
            Client::Gui::Screens::InGame::FurnaceScreen::FurnaceItems furnaceItems(3);
            for (int i = 0; i < 3 && i < static_cast<int>(update.items.size()); ++i)
                furnaceItems[static_cast<std::size_t>(i)] = update.items[i];
            const char* texture = update.containerType == 9 ? "blast_furnace.png"
                : update.containerType == 20 ? "smoker.png" : "furnace.png";
            auto screen = std::make_shared<Client::Gui::Screens::InGame::FurnaceScreen>(
                update.title.empty() ? "Furnace" : update.title,
                playerInventory_, std::move(furnaceItems),
                [](int, const inventory::ItemStack&) {}, onClose,
                onSlotClick,
                Client::Gui::Screens::InGame::AbstractInventoryScreen::DropStackCallback(),
                texture);
            furnaceScreen_ = screen;
            containerScreen_ = screen;
            openScreen_(screen);
            return;
        }

        // Java Registry.CONTAINER brewing_stand (id 10): 5 container
        // slots + player inventory, clicks go out as ClickWindow like
        // the other Java-protocol containers.
        if (update.containerType == 10) {
            Client::Gui::Screens::InGame::BrewingStandScreen::BrewingItems items(5);
            for (int i = 0; i < 5 && i < static_cast<int>(update.items.size()); ++i)
                items[static_cast<std::size_t>(i)] = update.items[i];
            auto screen = std::make_shared<Client::Gui::Screens::InGame::BrewingStandScreen>(
                update.title.empty() ? "Brewing Stand" : update.title,
                playerInventory_, std::move(items),
                [](int, const inventory::ItemStack&) {}, onClose,
                onSlotClick, onDropStack);
            brewingScreen_ = screen;
            containerScreen_ = screen;
            openScreen_(screen);
            return;
        }
        // Java Registry.CONTAINER hopper (id 15): 5 slots in one row.
        if (update.containerType == 15) {
            Client::Gui::Screens::InGame::HopperScreen::HopperItems items(5);
            for (int i = 0; i < 5 && i < static_cast<int>(update.items.size()); ++i)
                items[static_cast<std::size_t>(i)] = update.items[i];
            auto screen = std::make_shared<Client::Gui::Screens::InGame::HopperScreen>(
                update.title.empty() ? "Hopper" : update.title,
                playerInventory_, std::move(items),
                [](int, const inventory::ItemStack&) {}, onClose,
                onSlotClick, onDropStack);
            hopperScreen_ = screen;
            containerScreen_ = screen;
            openScreen_(screen);
            return;
        }
        auto screen = std::make_shared<Client::Gui::Screens::InGame::ChestScreen>(
            update.title.empty() ? "Chest" : update.title,
            playerInventory_, update.items,
            [](int, const inventory::ItemStack&) {}, onClose,
            update.containerSlots, onSlotClick, onDropStack);
        chestScreen_ = screen;
        containerScreen_ = screen;
        openScreen_(screen);
        return;
    }

    chestScreen_.reset();

    // Private protocol furnace family: the server reuses the container
    // sync packets (syncId != 0) for furnace slots/properties. Furnace
    // window slots 0-2 write via SetChestSlot (routed to the open
    // furnace); storage/hotbar go through SetInventorySlot like chests.
    if (update.containerType == 9 || update.containerType == 13 ||
        update.containerType == 20) {
        containerSyncId_ = update.syncId;
        Client::Gui::Screens::InGame::FurnaceScreen::FurnaceItems furnaceItems(3);
        for (int i = 0; i < 3 && i < static_cast<int>(update.items.size()); ++i)
            furnaceItems[static_cast<std::size_t>(i)] = update.items[i];
        const char* texture = update.containerType == 9 ? "blast_furnace.png"
            : update.containerType == 20 ? "smoker.png" : "furnace.png";
        auto onFurnaceSlotChanged = [this](int slot, const inventory::ItemStack& stack) {
            if (slot < 3) {
                auto packet = std::make_shared<
                    network::packet::c2s::play::SetChestSlotC2SPacket>();
                packet->slot = slot;
                packet->stack = stack;
                if (integratedClient_)
                    integratedClient_->getNetworkHandler()->sendPacket(packet);
                return;
            }
            const int unified = slot < 30 ? 9 + (slot - 3) : slot - 30;
            auto packet = std::make_shared<
                network::packet::c2s::play::SetInventorySlotC2SPacket>();
            packet->slot = unified;
            packet->stack = stack;
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
        auto screen = std::make_shared<Client::Gui::Screens::InGame::FurnaceScreen>(
            update.title.empty() ? "Furnace" : update.title,
            playerInventory_, std::move(furnaceItems),
            onFurnaceSlotChanged, onClose,
            Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback(),
            onDropStack, texture);
        furnaceScreen_ = screen;
        containerScreen_ = screen;
        openScreen_(screen);
        return;
    }

    // Private protocol anvil (Registry.CONTAINER id 7): same 3-slot
    // container layout as the furnace — inputs 0/1 write via
    // SetChestSlot, slot 2 is the take-only result, storage/hotbar go
    // through SetInventorySlot. Rename text goes out as
    // RenameItemC2SPacket like Java's AnvilScreen.
    if (update.containerType == 7) {
        containerSyncId_ = update.syncId;
        Client::Gui::Screens::InGame::AnvilScreen::AnvilItems anvilItems(3);
        for (int i = 0; i < 3 && i < static_cast<int>(update.items.size()); ++i)
            anvilItems[static_cast<std::size_t>(i)] = update.items[i];
        auto onAnvilSlotChanged = [this](int slot, const inventory::ItemStack& stack) {
            if (slot < 3) {
                auto packet = std::make_shared<
                    network::packet::c2s::play::SetChestSlotC2SPacket>();
                packet->slot = slot;
                packet->stack = stack;
                if (integratedClient_)
                    integratedClient_->getNetworkHandler()->sendPacket(packet);
                return;
            }
            const int unified = slot < 30 ? 9 + (slot - 3) : slot - 30;
            auto packet = std::make_shared<
                network::packet::c2s::play::SetInventorySlotC2SPacket>();
            packet->slot = unified;
            packet->stack = stack;
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
        auto onRename = [this](const std::string& name) {
            if (!integratedClient_) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::RenameItemC2SPacket>();
            packet->itemName = name;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
        auto screen = std::make_shared<Client::Gui::Screens::InGame::AnvilScreen>(
            update.title.empty() ? "Anvil" : update.title,
            playerInventory_, std::move(anvilItems),
            onAnvilSlotChanged, onClose, onRename,
            Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback(),
            onDropStack);
        anvilScreen_ = screen;
        containerScreen_ = screen;
        openScreen_(screen);
        return;
    }

    // Private protocol brewing stand (Registry.CONTAINER id 10): 5
    // container slots (ingredient/potions/fuel) write via SetChestSlot;
    // storage/hotbar go through SetInventorySlot like the furnace.
    if (update.containerType == 10) {
        containerSyncId_ = update.syncId;
        Client::Gui::Screens::InGame::BrewingStandScreen::BrewingItems items(5);
        for (int i = 0; i < 5 && i < static_cast<int>(update.items.size()); ++i)
            items[static_cast<std::size_t>(i)] = update.items[i];
        auto onBrewingSlotChanged = [this](int slot, const inventory::ItemStack& stack) {
            if (slot < 5) {
                auto packet = std::make_shared<
                    network::packet::c2s::play::SetChestSlotC2SPacket>();
                packet->slot = slot;
                packet->stack = stack;
                if (integratedClient_)
                    integratedClient_->getNetworkHandler()->sendPacket(packet);
                return;
            }
            const int unified = slot < 32 ? 9 + (slot - 5) : slot - 32;
            auto packet = std::make_shared<
                network::packet::c2s::play::SetInventorySlotC2SPacket>();
            packet->slot = unified;
            packet->stack = stack;
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
        auto screen = std::make_shared<Client::Gui::Screens::InGame::BrewingStandScreen>(
            update.title.empty() ? "Brewing Stand" : update.title,
            playerInventory_, std::move(items),
            onBrewingSlotChanged, onClose,
            Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback(),
            onDropStack);
        brewingScreen_ = screen;
        containerScreen_ = screen;
        openScreen_(screen);
        return;
    }

    // Private protocol hopper (Registry.CONTAINER id 15): 5 container
    // slots write via SetChestSlot; storage window 5-31 and hotbar
    // 32-40 map to unified player indices like the furnace.
    if (update.containerType == 15) {
        containerSyncId_ = update.syncId;
        Client::Gui::Screens::InGame::HopperScreen::HopperItems items(5);
        for (int i = 0; i < 5 && i < static_cast<int>(update.items.size()); ++i)
            items[static_cast<std::size_t>(i)] = update.items[i];
        auto onHopperSlotChanged = [this](int slot, const inventory::ItemStack& stack) {
            if (slot < 5) {
                auto packet = std::make_shared<
                    network::packet::c2s::play::SetChestSlotC2SPacket>();
                packet->slot = slot;
                packet->stack = stack;
                if (integratedClient_)
                    integratedClient_->getNetworkHandler()->sendPacket(packet);
                return;
            }
            const int unified = slot < 32 ? 9 + (slot - 5) : slot - 32;
            auto packet = std::make_shared<
                network::packet::c2s::play::SetInventorySlotC2SPacket>();
            packet->slot = unified;
            packet->stack = stack;
            if (integratedClient_)
                integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
        auto screen = std::make_shared<Client::Gui::Screens::InGame::HopperScreen>(
            update.title.empty() ? "Hopper" : update.title,
            playerInventory_, std::move(items),
            onHopperSlotChanged, onClose,
            Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback(),
            onDropStack);
        hopperScreen_ = screen;
        containerScreen_ = screen;
        openScreen_(screen);
        return;
    }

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
        "Chest", playerInventory_, update.items, onSlotChanged, onClose,
        27,
        Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback(),
        onDropStack));
}

void InGameScreen::applyContainerInventoryUpdates() {
    std::deque<ChunkLoadQueue::ContainerInventoryUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->containerInventoryUpdates);
    }
    auto screen = containerScreen_.lock();
    if (!screen) return;
    for (const auto& update : updates) {
        if (update.syncId != containerSyncId_) continue;
        for (const auto& entry : update.slots) screen->setWindowStack(entry.first, entry.second);
    }
}

void InGameScreen::applyContainerSlotUpdates() {
    std::deque<ChunkLoadQueue::ContainerSlotUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->containerSlotUpdates);
    }
    auto screen = containerScreen_.lock();
    if (!screen) return;
    for (const auto& update : updates) {
        if (update.syncId != containerSyncId_) continue;
        screen->setWindowStack(update.windowSlot, update.stack);
    }
}

void InGameScreen::applyContainerPropertyUpdates() {
    std::deque<ChunkLoadQueue::ContainerPropertyUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->containerPropertyUpdates);
    }
    // Property updates route to whichever container screen is live —
    // furnace (burn/cook), anvil (level cost) or brewing stand
    // (brewTime/fuel), all keyed by syncId.
    auto furnace = furnaceScreen_.lock();
    auto anvil = anvilScreen_.lock();
    auto brewing = brewingScreen_.lock();
    if (!furnace && !anvil && !brewing) return;
    for (const auto& update : updates) {
        if (update.syncId != containerSyncId_) continue;
        if (furnace) furnace->setProperty(update.propertyId, update.value);
        else if (anvil) anvil->setProperty(update.propertyId, update.value);
        else brewing->setProperty(update.propertyId, update.value);
    }
}

void InGameScreen::applyContainerCloseUpdates() {
    std::deque<int> syncIds;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        syncIds.swap(chunkLoadQueue_->containerCloseSyncIds);
    }
    if (syncIds.empty()) return;
    if (containerSyncId_ < 0 || syncIds.back() != containerSyncId_) return;
    chestScreen_.reset();
    furnaceScreen_.reset();
    anvilScreen_.reset();
    brewingScreen_.reset();
    containerScreen_.reset();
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
        packet->syncId = containerSyncId_ >= 0 ? containerSyncId_ : 0;
        if (integratedClient_)
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        craftingScreen_.reset();
        containerScreen_.reset();
        containerSyncId_ = -1;
        openScreen_(self);
    };

    // Java protocol: crafting-table clicks are ClickWindow on the table's
    // sync id (slot indices already match the Java window layout).
    Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback onCraftClick;
    if (integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol()) {
        onCraftClick = [this](int windowSlot, int button, int actionType,
                              const inventory::ItemStack& carried) {
            if (!integratedClient_ || windowSlot < -999) return;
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
    // Private protocol: cursor/Q drops become DropItemStack packets (the
    // crafting screen's own close path still returns the cursor to the
    // inventory via onCloseCursor).
    auto onDropStack =
        Client::Gui::Screens::InGame::AbstractInventoryScreen::DropStackCallback();
    if (!remoteJava) {
        onDropStack = [this](const inventory::ItemStack& stack) {
            if (stack.isEmpty() || !integratedClient_) return;
            auto packet = std::make_shared<
                network::packet::c2s::play::DropItemStackC2SPacket>();
            packet->stack = stack;
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        };
    }
    auto screen = std::make_shared<Client::Gui::Screens::InGame::CraftingScreen>(
        "Crafting", playerInventory_, update.grid, update.result,
        onSlotChanged, onCraft, onCloseCursor, onClose, onCraftClick,
        onDropStack);
    craftingScreen_ = screen;
    openScreen_(screen);
}

void InGameScreen::openMerchantScreen(
    const ChunkLoadQueue::MerchantUpdate& update) {
    if (!openScreen_ || !playerInventory_ || gameMode_ == "spectator") return;
    if (integratedClient_ &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol())
        return; // Java protocol merchant container isn't implemented.
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    const int entityId = update.entityId;
    auto onTrade = [this, entityId](int offerIndex) {
        if (!integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::MerchantTradeC2SPacket>();
        packet->entityId = entityId;
        packet->offerIndex = offerIndex;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    auto onClose = [this, self]() {
        merchantScreen_.reset();
        openScreen_(self);
    };
    // Player-inventory edits inside the trade GUI: unified slot index ->
    // SetInventorySlotC2SPacket (same mapping as the inventory screen).
    auto onSlotChanged = [this](int slot, const inventory::ItemStack& stack) {
        if (slot < 0 || slot >= inventory::PlayerInventory::MAIN_SIZE ||
            !integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::SetInventorySlotC2SPacket>();
        packet->slot = slot;
        packet->stack = stack;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };
    auto onDropStack = [this](const inventory::ItemStack& stack) {
        if (stack.isEmpty() || !integratedClient_) return;
        auto packet = std::make_shared<
            network::packet::c2s::play::DropItemStackC2SPacket>();
        packet->stack = stack;
        integratedClient_->getNetworkHandler()->sendPacket(packet);
    };

    auto screen = std::make_shared<Client::Gui::Screens::InGame::MerchantScreen>(
        update.title.empty() ? "Villager" : update.title, entityId,
        playerInventory_, std::move(onTrade), std::move(onClose),
        std::move(onSlotChanged), std::move(onDropStack));
    screen->setOffers(update.title, update.level, update.experience,
                      update.offers);
    merchantScreen_ = screen;
    openScreen_(screen);
}

void InGameScreen::applyPlayerKnockbackUpdates() {
    std::deque<ChunkLoadQueue::PlayerKnockbackUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->playerKnockbackUpdates);
    }
    for (const auto& update : updates)
        player_.takeKnockback(update.xMovement, update.zMovement,
                              update.speed);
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
                                 update.health, update.color, update.style,
                                 update.flags);
    }
}

void InGameScreen::applyTitleUpdates() {
    if (!inGameHud_) return;
    std::deque<ChunkLoadQueue::TitleUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        updates.swap(chunkLoadQueue_->titleUpdates);
    }
    for (const auto& update : updates) {
        inGameHud_->applyTitle(update.action, update.title, update.fadeIn,
                               update.stay, update.fadeOut);
    }
}

namespace {

// JSON text component -> §-formatted string for HUD text rendering.
// Falls back to the raw payload when parsing fails.
std::string componentToFormatted(const std::string& json) {
    if (json.empty()) return {};
    try {
        if (const auto component = Texts::Text::Serializer::fromJson(json))
            return component->asFormattedString();
    } catch (...) {
    }
    return json;
}

} // namespace

void InGameScreen::applyScoreboardUpdates() {
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        auto& queue = *chunkLoadQueue_;
        for (const auto& update : queue.scoreboardDisplayUpdates) {
            if (update.position >= 0 && update.position < 3)
                scoreboardDisplay_[update.position] = update.objectiveName;
            changed = true;
        }
        queue.scoreboardDisplayUpdates.clear();
        for (const auto& update : queue.scoreboardObjectiveUpdates) {
            if (update.action ==
                network::packet::s2c::play::ScoreboardObjectiveS2CPacket::ACTION_REMOVE) {
                scoreboardObjectives_.erase(update.name);
                scoreboardScores_.erase(update.name);
            } else {
                ScoreboardObjective objective;
                objective.displayText = componentToFormatted(update.displayTextJson);
                objective.hearts = update.type ==
                    network::packet::s2c::play::ScoreboardObjectiveS2CPacket::TYPE_HEARTS;
                scoreboardObjectives_[update.name] = std::move(objective);
            }
            changed = true;
        }
        queue.scoreboardObjectiveUpdates.clear();
        for (const auto& update : queue.scoreboardScoreUpdates) {
            auto& scores = scoreboardScores_[update.objectiveName];
            if (update.action ==
                network::packet::s2c::play::ScoreboardScoreS2CPacket::ACTION_REMOVE ||
                !update.hasValue) {
                scores.erase(update.entityName);
            } else {
                scores[update.entityName] = update.value;
            }
            changed = true;
        }
        queue.scoreboardScoreUpdates.clear();
        for (const auto& update : queue.teamsUpdates) {
            using TeamPacket = network::packet::s2c::play::TeamsS2CPacket;
            if (update.action == TeamPacket::ACTION_REMOVE) {
                scoreboardTeams_.erase(update.teamName);
                for (auto it = playerTeams_.begin(); it != playerTeams_.end();) {
                    if (it->second == update.teamName) it = playerTeams_.erase(it);
                    else ++it;
                }
            } else {
                if (update.action == TeamPacket::ACTION_CREATE ||
                    update.action == TeamPacket::ACTION_UPDATE) {
                    TeamInfo info;
                    info.displayName = componentToFormatted(update.displayNameJson);
                    info.prefix = componentToFormatted(update.prefixJson);
                    info.suffix = componentToFormatted(update.suffixJson);
                    info.color = update.color;
                    scoreboardTeams_[update.teamName] = std::move(info);
                }
                if (update.action == TeamPacket::ACTION_CREATE ||
                    update.action == TeamPacket::ACTION_ADD_MEMBERS ||
                    update.action == TeamPacket::ACTION_REMOVE_MEMBERS) {
                    for (const auto& player : update.players) {
                        if (update.action == TeamPacket::ACTION_REMOVE_MEMBERS)
                            playerTeams_.erase(player);
                        else
                            playerTeams_[player] = update.teamName;
                    }
                }
            }
            changed = true;
        }
        queue.teamsUpdates.clear();
    }
    if (changed) refreshScoreboardHud();
}

void InGameScreen::refreshScoreboardHud() {
    if (!inGameHud_) return;
    // Sidebar slot (position 1): Java renders the objective's scores sorted
    // descending.
    const std::string& sidebarName = scoreboardDisplay_[1];
    if (sidebarName.empty()) {
        inGameHud_->setScoreboard({}, {});
        return;
    }
    const auto objectiveIt = scoreboardObjectives_.find(sidebarName);
    if (objectiveIt == scoreboardObjectives_.end()) {
        inGameHud_->setScoreboard({}, {});
        return;
    }
    struct Entry {
        std::string name;   // §-formatted display name
        std::int32_t score;
    };
    std::vector<Entry> entries;
    if (const auto scoresIt = scoreboardScores_.find(sidebarName);
        scoresIt != scoreboardScores_.end()) {
        entries.reserve(scoresIt->second.size());
        for (const auto& [entityName, value] : scoresIt->second)
            entries.push_back({teamFormattedName(entityName), value});
    }
    std::stable_sort(entries.begin(), entries.end(),
                     [](const Entry& a, const Entry& b) { return a.score > b.score; });
    std::vector<Client::Gui::Hud::InGameHud::ScoreboardEntry> hudEntries;
    hudEntries.reserve(entries.size());
    for (auto& entry : entries)
        hudEntries.push_back({std::move(entry.name), entry.score,
                              objectiveIt->second.hearts});
    inGameHud_->setScoreboard(objectiveIt->second.displayText, std::move(hudEntries));
}

std::string InGameScreen::teamFormattedName(const std::string& playerName) const {
    const auto teamIt = playerTeams_.find(playerName);
    if (teamIt == playerTeams_.end()) return componentToFormatted(playerName);
    const auto infoIt = scoreboardTeams_.find(teamIt->second);
    if (infoIt == scoreboardTeams_.end()) return componentToFormatted(playerName);
    const TeamInfo& team = infoIt->second;
    std::string result;
    if (team.color >= 0 && team.color < 16) {
        // §-code order matches Formatting BLACK..WHITE (0-15).
        static const char codes[] = "0123456789abcdef";
        result += static_cast<char>(0xC2);
        result += static_cast<char>(0xA7);
        result += codes[team.color];
    }
    result += team.prefix;
    // Score entry names may arrive as JSON text components (fake players);
    // plain names pass through componentToFormatted unchanged.
    result += componentToFormatted(playerName);
    result += team.suffix;
    return result;
}

void InGameScreen::applyAdvancementUpdates() {
    std::deque<network::packet::s2c::play::AdvancementsS2CPacket> packets;
    std::deque<ChunkLoadQueue::AdvancementTabSelect> selects;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        packets.swap(chunkLoadQueue_->advancementPackets);
        selects.swap(chunkLoadQueue_->advancementTabSelects);
    }
    if (packets.empty() && selects.empty()) return;

    auto& store = *advancementStore_;
    for (const auto& packet : packets) {
        if (packet.clearCurrent) {
            store.advancements.clear();
            store.order.clear();
        }
        for (const auto& [id, def] : packet.toAdd) {
            auto [it, inserted] = store.advancements.try_emplace(id);
            it->second.id = id;
            it->second.def = def;
            if (inserted) store.order.push_back(id);
        }
        for (const auto& id : packet.toRemove) {
            store.advancements.erase(id);
            store.order.erase(
                std::remove(store.order.begin(), store.order.end(), id),
                store.order.end());
        }
        for (const auto& [id, entries] : packet.progress) {
            auto& entry = store.advancements[id]; // progress may precede def
            const bool wasComplete = AdvancementStore::isComplete(entry);
            entry.id = id;
            // Java AdvancementProgress is replaced wholesale per update —
            // criteria not mentioned in this packet reset to unobtained.
            entry.progress.clear();
            for (const auto& [criterion, criterionProgress] : entries)
                entry.progress[criterion] = criterionProgress;
            // Java AdvancementToast fires whenever an update reports a done
            // advancement (not only on transitions) — except on clearCurrent
            // packets, which never toast.
            if (!packet.clearCurrent && inGameHud_ && !wasComplete &&
                AdvancementStore::isComplete(entry) &&
                entry.def.hasDisplay && entry.def.display.showToast) {
                inGameHud_->pushAdvancementToast(
                    entry.def.display.icon,
                    componentToFormatted(entry.def.display.titleJson),
                    entry.def.display.frame);
            }
        }
    }
    for (const auto& select : selects)
        store.selectedTab = select.hasTab ? select.tabId : std::string{};
    ++store.version;
}

void InGameScreen::applyDimensionChange() {
    std::optional<int> pending = chunkManager_->takePendingDimension();
    if (!pending || *pending == dimension_) return;
    dimension_ = *pending;
    const int newDimension = *pending;

    // Java ClientPlayerEntity.onDimensionChanged: the client drops its
    // world, entities and chunk state, then the server streams the new
    // dimension's chunks around the (already teleported) player.
    passiveAnimals_.clear();
    droppedItems_.clear();
    fx_.clearTransient();
    spawnedAnimalChunks_.clear();
    animalNetTargets_.clear();
    itemNetTargets_.clear();
    serverSpawnedAnimalIds_.clear();
    pendingEntityVariants_.clear();
    pendingBeamTargets_.clear();
    receivedEntityPositions_ = false;
    receivedEntitySpawns_ = false;
    {
        std::lock_guard<std::mutex> lock(chunkLoadQueue_->mutex);
        // Chunk queue purging (old-dimension chunks/held/updates) and the
        // snapshot swap live in ClientChunkManager::onDimensionChange —
        // only entity-side queues remain here.
        chunkLoadQueue_->entitySpawnUpdates.clear();
        chunkLoadQueue_->entityPositionUpdates.clear();
        chunkLoadQueue_->entityDamageUpdates.clear();
        chunkLoadQueue_->entityDespawnIds.clear();
        chunkLoadQueue_->droppedItemSpawns.clear();
        chunkLoadQueue_->experienceOrbSpawns.clear();
        chunkLoadQueue_->itemFrameUpdates.clear();
        chunkLoadQueue_->entityVariantUpdates.clear();
        chunkLoadQueue_->entityBeamTargetUpdates.clear();
        chunkLoadQueue_->entityEmoteUpdates.clear();
        pendingItemFrameUpdates_.clear();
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

    // Replace the snapshot with an empty one centred on the player and
    // purge old-dimension chunk data so the next tick re-requests the
    // destination dimension's terrain. setDimension must run first —
    // onDimensionChange filters queued packets against the NEW id.
    chunkManager_->setDimension(newDimension);
    chunkManager_->onDimensionChange(player_.getX(), player_.getZ());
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
    auto& profiler = util::FrameProfiler::instance();
    // Screen-facing packet queues drain every rendered frame — tick() also
    // calls this, but GUIs must not wait up to 50 ms for a slot/result
    // update while a container screen is open.
    drainScreenSync();
    if (gameRenderer_ && snapshot_) {
        // Java GameRenderer.renderWorld runs inside the "level" profiler
        // section; "pick" (updateTargetedEntity raycast) and "center" are
        // its first children.
        profiler.push("level");
        if (gameOptions_.mipmapLevels != appliedMipmaps_) {
            appliedMipmaps_ = gameOptions_.mipmapLevels;
            gameRenderer_->setMipmaps(appliedMipmaps_);
        }
        // Calculate camera position based on perspective
        const auto cam = Render::GameRenderer::computeCamera(
            player_.getX(), player_.getY(), player_.getZ(),
            player_.getYaw(), player_.getPitch(), cameraPerspective_);
        const double camX = cam.x, camY = cam.y, camZ = cam.z;
        const float camYaw = cam.yaw, camPitch = cam.pitch;
        profiler.push("pick");
        const auto target = interactionManager_->raycastBlock(
            interactionManager_->getReachDistance());
        profiler.pop();
        profiler.push("center");
        profiler.pop();

        // Frame-rate easing toward the latest server transform. tick()
        // only runs at 20 Hz, so without this remote animals step between
        // ticks — very visible on fast movers like the ender dragon.
        // Java interpolates entity positions every rendered frame too.
        {
            const auto now = std::chrono::steady_clock::now();
            const double dtSec = lastNetEaseTime_.time_since_epoch().count() == 0
                ? 0.0
                : std::min(0.1, std::chrono::duration<double>(now - lastNetEaseTime_).count());
            lastNetEaseTime_ = now;
            if (dtSec > 0.0) {
                const double ease = 1.0 - std::exp(-dtSec / 0.08);
                for (const auto& animal : passiveAnimals_) {
                    if (!animal || animal->isDead()) continue;
                    const auto it = animalNetTargets_.find(animal->getId());
                    if (it == animalNetTargets_.end()) continue;
                    const auto& t = it->second;
                    animal->setPosition(
                        animal->getX() + (t.x - animal->getX()) * ease,
                        animal->getY() + (t.y - animal->getY()) * ease,
                        animal->getZ() + (t.z - animal->getZ()) * ease);
                    float yawDiff = t.yaw - animal->getYaw();
                    while (yawDiff > 180.0f) yawDiff -= 360.0f;
                    while (yawDiff < -180.0f) yawDiff += 360.0f;
                    animal->setRotation(animal->getYaw() + yawDiff * static_cast<float>(ease), t.pitch);
                }
            }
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
            // Java ElytraFeatureRenderer: wings render whenever the chest
            // equipment slot (EquipmentSlot ordinal 4) holds an elytra.
            bool remoteElytra = false;
            if (remote.equipment[4].itemId > 0) {
                if (const auto* def = inventory::ItemRegistry::byId(
                        remote.equipment[4].itemId))
                    remoteElytra =
                        def->identifier == "minecraft:elytra";
            }
            renderableRemotePlayers_.push_back(
                {remote.x, remote.y, remote.z, remote.yaw, remote.pitch, remote.headYaw,
                 false, false, remoteElytra, remote.limbAngle, remote.limbDistance,
                 remote.name, remote.skinTexture, remote.armor,
                 remote.equipment[0].itemId, remote.equipment[1].itemId,
                 remote.hurtTime > 0 ? 1.0f : 0.0f,
                 0.0f, 0.0f});
        }
        // Third-person self (Java renders the local player through the same
        // PlayerRenderer path): armor, held items and head look come from
        // the local inventory so F5 shows the same gear other players see.
        // Java LivingEntityRenderer: isInvisibleTo() has no self-exception —
        // an invisible player does not see their own third-person model.
        const bool selfInvisible =
            ::client::StatusEffects::has(effect::Id::INVISIBILITY);
        const bool thirdPersonSelf = cameraPerspective_ != 0 &&
                                     gameMode_ != "spectator" &&
                                     !selfInvisible;
        Render::SelfViewInput selfInput;
        selfInput.hurtFlash = player_.isHurt() ? 1.0f : 0.0f;
        {
            const auto& vel = player_.getVelocity();
            selfInput.velX = vel.x;
            selfInput.velY = vel.y;
            selfInput.velZ = vel.z;
        }
        if (thirdPersonSelf && playerInventory_) {
            selfInput.x = player_.getX();
            selfInput.y = player_.getY();
            selfInput.z = player_.getZ();
            selfInput.yaw = player_.getYaw();
            selfInput.pitch = player_.getPitch();
            selfInput.sneaking = player_.isSneaking();
            selfInput.fallFlying = player_.isFallFlying();
            selfInput.limbAngle = player_.getLimbAngle();
            selfInput.limbDistance = player_.getLimbDistance();
            selfInput.inventory = playerInventory_.get();
        }
        const Render::RemotePlayerView selfView = gameRenderer_
            ? gameRenderer_->buildSelfView(selfInput)
            : Render::RemotePlayerView{};
        Render::RenderEnvironment renderEnv;
        renderEnv.env.timeOfDayTicks = worldTimeTicks_;
        renderEnv.env.totalTimeTicks = worldTimeTotal_;
        renderEnv.env.rainLevel = rainLevel_;
        renderEnv.env.thunderLevel = thunderLevel_;
        renderEnv.env.dimension = dimension_;
        renderEnv.env.nightVision = nightVisionStrength_;
        // Java ServerWorld.getBrightness returns 1.0 in debug worlds —
        // the whole world renders fullbright regardless of light level.
        renderEnv.dynamicLighting = gameOptions_.dynamicLighting &&
            !::world::activeIsDebugWorld();
        renderEnv.smoothLighting = gameOptions_.smoothLighting;
        renderEnv.fancyGraphics = gameOptions_.fancyGraphics;
        renderEnv.env.weatherEffects = gameOptions_.skyTimeEffects;
        fx_.updateExplosionParticles(gameRenderer_.get());
        // Java GameRenderer.renderWorld -> InGameOverlayRenderer:
        // renderFireOverlay runs in first person only and never for
        // spectators, gated on player.isOnFire (fireTicks > 0).
        gameRenderer_->setFireOverlay(
            ::client::StatusEffects::fireTicks() > 0 &&
            cameraPerspective_ == 0 && gameMode_ != "spectator");
        {
            const auto* death = fx_.dragonDeath();
            gameRenderer_->updateDragonDeathBeams(passiveAnimals_,
                death ? death->entityId : 0, death ? death->ticks : 0);
        }
        gameRenderer_->render(snapshot_, width_, height_, renderEnv,
                      camX, camY, camZ, camYaw, camPitch,
                      static_cast<float>(gameOptions_.fov),
                      player_.getStandingEyeHeight(),
                      player_.getX(), player_.getY(), player_.getZ(), player_.getYaw(),
                      player_.getLimbAngle(), player_.getLimbDistance(),
                      cameraPerspective_ != 0 && gameMode_ != "spectator" &&
                          !selfInvisible,
                      player_.isSneaking(),
                      cameraPerspective_ == 0 && gameMode_ != "spectator",
                      playerInventory_ && !playerInventory_->getMainHandStack().isEmpty()
                          ? playerInventory_->getMainHandStack().item : 0,
                      playerInventory_ && !playerInventory_->offHand[0].isEmpty()
                          ? playerInventory_->offHand[0].item : 0,
                      player_.getHandSwingProgress(),
                      renderableAnimals_, renderableItems_, renderableRemotePlayers_,
                      thirdPersonSelf ? &selfView : nullptr,
                      target.has_value(), target ? target->pos.getX() : 0,
                      target ? target->pos.getY() : 0, target ? target->pos.getZ() : 0,
                      interactionManager_->isBreakingBlock() &&
                          interactionManager_->blockBreakingProgress() > 0.0,
                      interactionManager_->currentBreakingPos()
                          ? interactionManager_->currentBreakingPos()->getX() : 0,
                      interactionManager_->currentBreakingPos()
                          ? interactionManager_->currentBreakingPos()->getY() : 0,
                      interactionManager_->currentBreakingPos()
                          ? interactionManager_->currentBreakingPos()->getZ() : 0,
                      std::clamp(static_cast<int>(
                          interactionManager_->blockBreakingProgress() * 10.0), 0, 9),
                      showEntityHitboxes_);
        chunkManager_->setInitialMeshSubmitted();
        profiler.pop();  // "level"
    }
}

void InGameScreen::updateWorldIcon() {
    // Port of Java GameRenderer.updateWorldIcon — the gating (icon.png
    // existence, >10 loaded chunks, mesh finished, 1s throttle) lives in
    // GameRenderer now.
    if (worldIconPath_.empty() || worldIconPresent_ || !gameRenderer_) return;
    if (gameRenderer_->updateWorldIcon(snapshot_, worldIconPath_)) {
        worldIconPresent_ = true;
        ::util::Logger::info("World", "Saved world icon to " + worldIconPath_.string());
    }
}

void InGameScreen::render(const DrawContext& context, double /*mouseX*/, double /*mouseY*/) {
    // Local FPS sampler for the F3 debug overlay.
    ++debugFrames_;
    const auto fpsNow = std::chrono::steady_clock::now();
    if (fpsNow - debugFpsSampleTime_ >= std::chrono::seconds(1)) {
        debugFps_ = debugFrames_ /
                    std::chrono::duration<double>(fpsNow - debugFpsSampleTime_).count();
        debugFrames_ = 0;
        debugFpsSampleTime_ = fpsNow;
    }
    // Per-frame instant FPS for the F3+3 history graph (~4s @60fps).
    if (debugLastFrameTime_ != std::chrono::steady_clock::time_point{}) {
        const double dt = std::chrono::duration<double>(fpsNow - debugLastFrameTime_).count();
        if (dt > 0.0001) {
            debugInstantFpsHistory_.push_back(1.0 / dt);
            if (debugInstantFpsHistory_.size() > 240)
                debugInstantFpsHistory_.pop_front();
        }
    }
    debugLastFrameTime_ = fpsNow;

    // Render the 3-D world — renderWorld() sections itself as Java's
    // gameRenderer→level (pick/center/camera/world passes/hand).
    renderWorld();
    updateWorldIcon();
    // Java gameRenderer→gui: everything after the world pass (nametags,
    // HUD, overlays, screens) is the gui profiler section.
    auto& profiler = util::FrameProfiler::instance();
    profiler.push("gui");

    // Nametags above remote players (Java renders the profile name over
    // the head within ~64 blocks). Screen-space text projected through the
    // same view-projection matrix the world pass used (kept inside
    // GameRenderer during render()).
    if (context.text && gameRenderer_) {
        for (const auto& remote : renderableRemotePlayers_) {
            if (remote.name.empty()) continue;
            const double dx = remote.x - player_.getX();
            const double dy = remote.y - player_.getY();
            const double dz = remote.z - player_.getZ();
            if (dx * dx + dy * dy + dz * dz > 64.0 * 64.0) continue;
            double projX = 0.0, projY = 0.0;
            if (!gameRenderer_->projectToScreen(
                    remote.x, remote.y + 2.3, remote.z, projX, projY))
                continue; // behind the camera
            const int sx = static_cast<int>(projX);
            const int sy = static_cast<int>(projY);
            // Java renders nametags at a constant screen size; scale with
            // distance instead so the tag grows as you walk up to the player.
            const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const int scale = std::clamp(
                static_cast<int>(std::lround(14.0 / std::max(dist, 0.5))), 1, 4);
            // Team prefix/suffix/color (Java PlayerTeam.formatName) plus the
            // below-name score when an objective is displayed there.
            const std::string displayName = teamFormattedName(remote.name);
            const int textW = context.textWidth
                ? context.textWidth(displayName, scale) : 0;
            // Dark translucent plate behind the text (Java's 0x40000000 bg).
            if (context.fill) {
                context.fill(sx - textW / 2 - scale, sy - scale,
                             textW + 2 * scale, 9 * scale, 0x40000000u);
            }
            context.text(displayName, sx, sy, 0xffffffffu, true, scale);
            if (!scoreboardDisplay_[2].empty()) {
                if (const auto objIt = scoreboardObjectives_.find(scoreboardDisplay_[2]);
                    objIt != scoreboardObjectives_.end()) {
                    if (const auto scoresIt = scoreboardScores_.find(scoreboardDisplay_[2]);
                        scoresIt != scoreboardScores_.end()) {
                        if (const auto scoreIt = scoresIt->second.find(remote.name);
                            scoreIt != scoresIt->second.end()) {
                            const std::string scoreText = std::to_string(scoreIt->second);
                            context.text(scoreText, sx, sy + 10 * scale,
                                         0xffffffffu, true, scale);
                        }
                    }
                }
            }
        }
    }

    // --- HUD ---
    // Java InGameHud.renderCrosshair: hidden outside first-person view.
    if (context.crosshair && cameraPerspective_ == 0) {
        context.crosshair(width_ / 2, height_ / 2);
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

    // Java blindness: a dark overlay whose alpha follows the ramped
    // strength (full darkness while BLINDNESS is active).
    if (blindnessAlpha_ > 0.01f && context.fill) {
        const auto alpha = static_cast<unsigned int>(
            std::clamp(blindnessAlpha_ * 0.85f, 0.0f, 1.0f) * 255.0f) << 24;
        context.fill(0, 0, width_, height_, alpha);
    }

    // On-fire overlay is rendered in the world pass by
    // FireOverlayRenderer (Java InGameOverlayRenderer.renderFireOverlay —
    // two view-space quads textured with the fire_1 animation strip).

    // Render hotbar and HUD
    if (inGameHud_) {
        inGameHud_->render(context, width_, height_);
    }

    // Java PlayerListHud: the tab list is an overlay shown while Tab is
    // held — it draws above the HUD but under chat.
    if (window_.isKeyDown(GLFW_KEY_TAB)) {
        renderPlayerList(context);
    }
    if (debugOverlay_) {
        renderDebugOverlay(context);
    }
    // Profiler pie / FPS graph draw in MinecraftClient::run inside the
    // "fpsPie" section (Java drawProfilerResults), not here.

    // Sleep overlay: fade to black while the bed skips the night, then
    // fade back — triggered by the server's time jump (see
    // applyWorldTimeUpdate).
    // if (sleepOverlayTicks_ >= 0.0 && context.fill) {
    //     double t = sleepOverlayTicks_;
    //     double fade;
    //     if (t < 20.0) fade = t / 20.0;
    //     else if (t > 80.0) fade = (100.0 - t) / 20.0;
    //     else fade = 1.0;
    //     fade = std::clamp(fade, 0.0, 1.0);
    //     const auto alpha = static_cast<unsigned int>(fade * 255.0) << 24;
    //     context.fill(0, 0, width_, height_, alpha);
    //     if (context.text && fade > 0.35) {
    //         const std::string msg = "You slept until morning";
    //         const int scale = 3;
    //         const int tw = context.textWidth
    //             ? context.textWidth(msg, scale)
    //             : static_cast<int>(msg.size()) * 6 * scale;
    //         const unsigned int color =
    //             (static_cast<unsigned int>(
    //                  std::clamp((fade - 0.35) / 0.65 * 255.0, 0.0, 255.0))
    //              << 24) | 0x00ffffffu;
    //         context.text(msg, (width_ - tw) / 2, height_ / 2 - 8, color,
    //                      true, scale);
    //     }
    // }

    if (context.text) {
        // The always-on XYZ readout duplicates the F3 debug overlay's
        // position line — hide it while the overlay is up.
        if (!debugOverlay_) {
            const std::string pos =
                "XYZ: " +
                std::to_string(static_cast<int>(player_.getX())) + " / " +
                std::to_string(static_cast<int>(player_.getY())) + " / " +
                std::to_string(static_cast<int>(player_.getZ()));
            context.text(pos, 4, 4, 0xffffffff, false, 2);
        }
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
        const std::string display = chatMessageDisplay(*message);
        const int textWidth = context.textWidth ? context.textWidth(display, chatFontScale)
                                                : static_cast<int>(display.size()) * 6 * chatFontScale;
        const int backgroundWidth = std::min(chatWidth, textWidth + 6);
        if (context.fill) context.fill(2, chatY - 2, backgroundWidth, chatRowHeight, 0x66000000u);
        if (context.text) context.text(display, 4, chatY, 0xffffffffu, false, chatFontScale);
    }

    profiler.pop();  // "gui"
}

void InGameScreen::renderPlayerList(const DrawContext& context) {
    if (!context.text || !context.fill || !context.image) return;

    struct TabEntry {
        std::string uuidHex;
        std::string name;
        std::string skinPath;
        int gameMode = -1;
        int latency = 0;
    };
    std::vector<TabEntry> entries;
    entries.reserve(playerList_.size() + 1);
    for (const auto& [uuidHex, info] : playerList_) {
        if (info.name.empty()) continue;
        TabEntry entry;
        entry.uuidHex = uuidHex;
        entry.name = info.name;
        entry.gameMode = info.gameMode;
        entry.latency = info.latency;
        if (!info.skinUrl.empty()) {
            entry.skinPath = requestSkinTexture(info.skinUrl, uuidHex);
        }
        entries.push_back(std::move(entry));
    }
    // Java's player list includes the local player; offline-mode servers
    // sometimes omit self from PlayerListS2C, so add it when missing.
    const std::string& selfName = gameOptions_.playerName.empty()
        ? player_.getName() : gameOptions_.playerName;
    bool hasSelf = false;
    for (const auto& entry : entries) {
        if (entry.name == selfName) { hasSelf = true; break; }
    }
    if (!hasSelf && !selfName.empty()) {
        int gameMode = 0; // survival
        if (gameMode_ == "creative") gameMode = 1;
        else if (gameMode_ == "adventure") gameMode = 2;
        else if (gameMode_ == "spectator") gameMode = 3;
        entries.push_back({playerUuid_, selfName, {}, gameMode, -1});
    }
    if (entries.empty()) return;

    // Java EntryOrderComparator: non-spectators first, then name A-Z
    // (case-insensitive; scoreboard teams aren't modelled).
    std::sort(entries.begin(), entries.end(), [](const TabEntry& a, const TabEntry& b) {
        const bool aSpectator = a.gameMode == 3;
        const bool bSpectator = b.gameMode == 3;
        if (aSpectator != bSpectator) return !aSpectator;
        std::string lowerA = a.name;
        std::string lowerB = b.name;
        for (char& c : lowerA) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : lowerB) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return lowerA < lowerB;
    });
    if (entries.size() > 80) entries.resize(80); // Java caps the list at 80

    // Java column math: rows m, columns k with m <= 20, filled column-major.
    const int count = static_cast<int>(entries.size());
    int cols = 1;
    int rows = count;
    while (rows > 20) {
        ++cols;
        rows = (count + cols - 1) / cols;
    }

    // HUD renders at 3x Java gui scale: 9px row -> 27px, 8px head -> 24px.
    constexpr int kCellH = 27;
    constexpr int kColGap = 15;
    constexpr int kHeadSlot = 30;  // 24px face + gap before the name
    constexpr int kPingSlot = 36;  // 30px bars sprite + gap
    constexpr int kPad = 12;
    constexpr int kNameScale = 2;
    int nameWidth = 0;
    for (const auto& entry : entries) {
        nameWidth = std::max(nameWidth,
                             context.textWidth ? context.textWidth(entry.name, kNameScale) : 0);
    }
    int colWidth = kHeadSlot + nameWidth + kPingSlot + kPad;
    int totalWidth = cols * colWidth + (cols - 1) * kColGap;
    const int maxWidth = std::max(width_ - 60, cols * (nameWidth + 60));
    if (totalWidth > maxWidth) {
        colWidth = std::max(nameWidth + kPingSlot + kPad,
                            (maxWidth - (cols - 1) * kColGap) / cols);
        totalWidth = cols * colWidth + (cols - 1) * kColGap;
    }
    const int startX = (width_ - totalWidth) / 2;
    const int startY = 30;

    if (context.clip) {
        context.clip(startX - 3, startY - 3, totalWidth + 6, rows * kCellH + 6);
    }
    context.fill(startX - 3, startY - 3, totalWidth + 6, rows * kCellH + 6, 0x80000000u);
    for (int i = 0; i < count; ++i) {
        const int col = i / rows;
        const int row = i % rows;
        const TabEntry& entry = entries[static_cast<std::size_t>(i)];
        const int cellX = startX + col * (colWidth + kColGap);
        const int cellY = startY + row * kCellH;
        context.fill(cellX, cellY, colWidth, 24, 0x20000000u);

        // Skin face (8x8 at u=8,v=8) + hat overlay (u=40,v=8) from the 64x64
        // skin; steve.png is the vanilla default-skin fallback.
        const std::string& skin = entry.skinPath.empty()
            ? std::string("minecraft/textures/entity/steve.png") : entry.skinPath;
        context.image(skin, cellX + 1, cellY + 1, 22, 22, 8, 8, 8, 8, 64, 64, 0xffffffffu);
        context.image(skin, cellX + 1, cellY + 1, 22, 22, 40, 8, 8, 8, 64, 64, 0xffffffffu);

        const unsigned int nameColor = entry.gameMode == 3 ? 0xffaaaa00u : 0xffffffffu;
        context.text(entry.name, cellX + kHeadSlot, cellY + 5, nameColor, false, kNameScale);

        // Java renderLatencyIcon: ping bars from icons.png (0, 176+l*8).
        const int level = entry.latency < 0 ? 5
            : entry.latency < 150 ? 0
            : entry.latency < 300 ? 1
            : entry.latency < 600 ? 2
            : entry.latency < 1000 ? 3 : 4;
        context.image("minecraft/textures/gui/icons.png",
                      cellX + colWidth - kPingSlot + 3, cellY + 1,
                      30, 24, 0, 176 + level * 8, 10, 8, 256, 256, 0xffffffffu);
    }
    if (context.resetClip) context.resetClip();
}

void InGameScreen::renderDebugOverlay(const DrawContext& context) {
    if (!context.text) return;
    constexpr int kScale = 2;
    constexpr int kLineH = 18;
    const auto line = [&](int x, int y, const std::string& text) {
        context.text(text, x, y, 0xffffffffu, false, kScale);
    };

    const double px = player_.getX(), py = player_.getY(), pz = player_.getZ();
    char buffer[192];

    // Left column — Java DebugHud's primary info block.
    std::vector<std::string> left;
    left.emplace_back("Java: JavaStone 1.16.1");
    const double frameMs = debugFps_ > 0.0 ? 1000.0 / debugFps_ : 0.0;
    std::snprintf(buffer, sizeof(buffer), "%d fps (%.3f ms)",
                  static_cast<int>(debugFps_ + 0.5), frameMs);
    left.emplace_back(buffer);
    std::snprintf(buffer, sizeof(buffer), "XYZ: %.3f / %.3f / %.3f", px, py, pz);
    left.emplace_back(buffer);
    std::snprintf(buffer, sizeof(buffer), "Block: %d %d %d",
                  static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)),
                  static_cast<int>(std::floor(pz)));
    left.emplace_back(buffer);

    const int chunkX = static_cast<int>(std::floor(px / 16.0));
    const int chunkZ = static_cast<int>(std::floor(pz / 16.0));
    const int regionX = chunkX >> 5, regionZ = chunkZ >> 5;
    std::snprintf(buffer, sizeof(buffer), "Chunk: %d %d in %d %d f: %d %d",
                  chunkX, chunkZ, regionX, regionZ,
                  chunkX - (regionX << 5), chunkZ - (regionZ << 5));
    left.emplace_back(buffer);

    // Java Facing: 8-wind name + axis hint for cardinals + (yaw / pitch).
    float yaw = player_.getYaw();
    while (yaw < 0.0f) yaw += 360.0f;
    while (yaw >= 360.0f) yaw -= 360.0f;
    static const char* const kDirections[] = {
        "south", "south west", "west", "north west",
        "north", "north east", "east", "south east"
    };
    const int dirIndex = static_cast<int>(std::lround(yaw / 45.0f)) % 8;
    std::string facing = std::string("Facing: ") + kDirections[dirIndex];
    if (dirIndex % 2 == 0) {
        switch (dirIndex) {
            case 0: facing += " (towards positive Z)"; break;
            case 2: facing += " (towards negative X)"; break;
            case 4: facing += " (towards negative Z)"; break;
            case 6: facing += " (towards positive X)"; break;
        }
    }
    std::snprintf(buffer, sizeof(buffer), " (%.1f / %.1f)",
                  yaw, player_.getPitch());
    facing += buffer;
    left.emplace_back(facing);

    // Biome under the player's feet from the snapshot's per-column ids.
    const std::string biome = clientWorld_
        ? clientWorld_->biomeNameAt(px, pz) : "?";
    left.emplace_back("Biome: " + biome);
    left.emplace_back("Gamemode: " + gameMode_);

    // Right column — Java's secondary block (entity counts, server info).
    std::vector<std::string> right;
    std::snprintf(buffer, sizeof(buffer),
                  "All: %d, players: %d, mobs: %d, items: %d",
                  remotePlayers_.size() + 1 +
                      static_cast<int>(passiveAnimals_.size()) +
                      static_cast<int>(droppedItems_.size()),
                  static_cast<int>(remotePlayers_.size()) + 1,
                  static_cast<int>(passiveAnimals_.size()),
                  static_cast<int>(droppedItems_.size()));
    right.emplace_back(buffer);
    right.emplace_back("Type: Integrated singleplayer server");
    right.emplace_back("Render Distance: " + std::to_string(clientViewDistance_) + " chunks");
    right.emplace_back("Dimension: " +
        std::string(world::dimensionName(static_cast<world::Dimension>(dimension_))));
    right.emplace_back("Seed: " + std::to_string(worldSeed_));
    std::snprintf(buffer, sizeof(buffer), "Time: %.0f",
                  std::fmod(worldTimeTicks_, 24000.0));
    right.emplace_back(buffer);

    // Java F3+1 reduced debug info: only the essential position block.
    const std::size_t leftCount = debugReducedInfo_
        ? std::min<std::size_t>(left.size(), 8) : left.size();
    int y = 4;
    for (std::size_t i = 0; i < leftCount; ++i, y += kLineH) line(4, y, left[i]);
    if (!debugReducedInfo_) {
        const int rx = width_ / 2 + 8;
        y = 4;
        for (const auto& text : right) { line(rx, y, text); y += kLineH; }
    }
}

void InGameScreen::renderProfilerCharts(const DrawContext& context) {
    if (showProfilerPie_) renderProfilerPie(context);
    if (showFpsGraph_) renderFpsGraph(context);
}

// Java MinecraftClient.drawProfilerResults: the profiler pie sits
// bottom-right inside a translucent backdrop, legend rows below the pie.
// debugPieTree_ is the last completed 1s window's section tree (Java's
// ProfilerResult); debugPiePath_ drills into children like
// openProfilerSection. Slice percentages show both
// parentSectionUsagePercentage and totalUsagePercentage columns.
namespace {
const util::FrameProfiler::Node* profilerNodeAtPath(
    const util::FrameProfiler::Node& root, const std::string& path) {
    const util::FrameProfiler::Node* node = &root;
    std::size_t pos = 0;
    while (pos <= path.size()) {
        const std::size_t sep = path.find('\x1e', pos);
        const std::string segment = path.substr(
            pos, sep == std::string::npos ? std::string::npos : sep - pos);
        if (segment.empty()) break;
        const auto it = std::find_if(node->children.begin(),
            node->children.end(),
            [&](const util::FrameProfiler::Node& child) {
                return child.name == segment;
            });
        if (it == node->children.end()) return nullptr;
        node = &*it;
        if (sep == std::string::npos) break;
        pos = sep + 1;
    }
    return node;
}
} // namespace

void InGameScreen::renderProfilerPie(const DrawContext& context) {
    if (!context.fill || !context.text || debugPieTree_.children.empty()) return;
    int fbW = 0, fbH = 0;
    window_.getFramebufferSize(fbW, fbH);
    if (fbW <= 0 || fbH <= 0 || height_ <= 0) return;
    const double px = static_cast<double>(fbH) / height_;  // fb px per gui px
    // Enlarged vs Java's 160x80 (fb px): 256x128 keeps the 2:1 ellipse.
    const double rx = 256.0 / px;
    const double ry = 128.0 / px;
    if (rx < 12.0 || ry < 6.0) return;

    // Resolve the drilled-in section; root shows the frame's top-level
    // sections (scheduledExecutables, tick, sound, render, gameRenderer,
    // toasts, fpsPie, blit, updateDisplay, yield — Java's ProfilerResult).
    const util::FrameProfiler::Node* node = profilerNodeAtPath(
        debugPieTree_, debugPiePath_);
    if (!node) { debugPiePath_.clear(); node = &debugPieTree_; }
    const std::vector<util::FrameProfiler::Node>& slices = node->children;
    if (slices.empty()) return;
    const std::string sectionName = debugPiePath_.empty()
        ? "ROOT" : node->name;

    double parentTotal = node->totalMs;
    if (parentTotal <= 0.0) {
        for (const auto& slice : slices) parentTotal += slice.totalMs;
    }
    double rootTotal = 0.0;
    for (const auto& slice : debugPieTree_.children) rootTotal += slice.totalMs;
    if (parentTotal <= 0.0 || rootTotal <= 0.0) return;

    static const unsigned int kPalette[] = {
        0xffff5555u, 0xff55ff55u, 0xff5555ffu, 0xffffff55u, 0xffff55ffu,
        0xff55ffffu, 0xffffaaaau, 0xffaaffaau, 0xffaaaaffu, 0xffaaaaaau,
        0xfff0f0f0u, 0xff5050ffu,
    };
    constexpr int kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);

    // Legend rows: "[N] name" left; parent% and total% right columns
    // (Java draws both — identical at root, distinct when drilled down).
    // Text renders at 2x gui scale for readability.
    constexpr int kTextScale = 2;
    const int maxRows = static_cast<int>(
        std::min<std::size_t>(slices.size(), 10));
    const int rowH = 18;
    const int padX = 10, padTop = 8, padBottom = 8, titleH = 22, pieGap = 10;
    const int pctColW = 56;
    int widest = 0;
    for (int i = 0; i < maxRows; ++i) {
        char label[96];
        std::snprintf(label, sizeof(label), "[%d] %s", i + 1,
                      slices[i].name.c_str());
        widest = std::max(widest,
            context.textWidth(label, kTextScale) + pctColW * 2 + 20);
    }
    const int bgW = std::max(static_cast<int>(rx * 2.0), widest) + padX * 2;
    const int bgH = padTop + titleH + static_cast<int>(ry * 2.0) + pieGap +
                    maxRows * rowH + padBottom;
    // Anchor the pie's right edge ~14 gui px from the screen edge.
    const int anchorX = static_cast<int>(std::lround(width_ - rx - 14.0));
    int bgX = static_cast<int>(std::lround(anchorX - bgW * 0.5));
    bgX = std::clamp(bgX, 4, std::max(4, width_ - bgW - 4));
    const int bgY = std::max(4, height_ - 4 - bgH);
    const int pieCx = bgX + bgW / 2;
    const int pieCy = bgY + padTop + titleH + static_cast<int>(ry);
    const int legendTop = pieCy + static_cast<int>(ry) + pieGap;
    const int pctRight = bgX + bgW - padX;
    const int pctMid = pctRight - pctColW;

    context.fill(bgX, bgY, bgW, bgH, 0xc8000000u);

    // Title: section name ("ROOT" at top level) + total ms — Java shows the
    // section's totalUsagePercentage, but root's is always ~100%, so the
    // window's wall-time is more useful here.
    context.text(sectionName, bgX + padX, bgY + padTop, 0xffffffffu, false, kTextScale);
    char totalLabel[32];
    std::snprintf(totalLabel, sizeof(totalLabel), "%.1f ms", parentTotal);
    context.text(totalLabel, pctRight -
                 context.textWidth(totalLabel, kTextScale), bgY + padTop,
                 0xffffffffu, false, kTextScale);

    // Ellipse rasterization: for each pixel row, atan2(dx, -dy) gives the
    // angle from 12 o'clock clockwise; cumulative slice fractions pick the
    // wedge color (Java draws parametric ellipse arcs — visually identical).
    const int y0 = static_cast<int>(std::ceil(pieCy - ry));
    const int y1 = static_cast<int>(std::floor(pieCy + ry));
    for (int y = y0; y <= y1; ++y) {
        const double ndy = (y - pieCy) / ry;
        if (ndy < -1.0 || ndy > 1.0) continue;
        const double half = rx * std::sqrt(1.0 - ndy * ndy);
        const int x0 = static_cast<int>(std::lround(pieCx - half));
        const int x1 = static_cast<int>(std::lround(pieCx + half));
        int runStart = -1;
        unsigned int runColor = 0;
        for (int x = x0; x <= x1; ++x) {
            double angle = std::atan2(static_cast<double>(x - pieCx),
                                      static_cast<double>(-(y - pieCy)));
            if (angle < 0.0) angle += 2.0 * M_PI;
            const double frac = angle / (2.0 * M_PI);
            double acc = 0.0;
            std::size_t idx = slices.size() - 1;
            for (std::size_t i = 0; i < slices.size(); ++i) {
                acc += slices[i].totalMs / parentTotal;
                if (frac < acc) { idx = i; break; }
            }
            const unsigned int color = kPalette[idx % kPaletteSize];
            if (runStart < 0) { runStart = x; runColor = color; }
            else if (color != runColor) {
                context.fill(runStart, y, x - runStart, 1, runColor);
                runStart = x;
                runColor = color;
            }
        }
        if (runStart >= 0 && x1 >= runStart)
            context.fill(runStart, y, x1 - runStart + 1, 1, runColor);
    }

    for (int i = 0; i < maxRows; ++i) {
        const auto& slice = slices[i];
        const unsigned int color = kPalette[i % kPaletteSize];
        const int ly = legendTop + i * rowH;
        char label[96];
        std::snprintf(label, sizeof(label), "[%d] %s", i + 1, slice.name.c_str());
        // Truncate the name so the percent columns never collide.
        const int pctW = context.textWidth("100.0%", kTextScale);
        const int maxNameW = pctMid - (bgX + padX) - 8;
        while (context.textWidth(label, kTextScale) > maxNameW) {
            const std::size_t len = std::strlen(label);
            if (len <= 4) break;
            label[len - 1] = '\0';
        }
        context.text(label, bgX + padX, ly, color, false, kTextScale);
        char pct[24];
        std::snprintf(pct, sizeof(pct), "%.1f%%",
                      slice.totalMs / parentTotal * 100.0);
        context.text(pct, pctMid - context.textWidth(pct, kTextScale), ly,
                     color, false, kTextScale);
        std::snprintf(pct, sizeof(pct), "%.1f%%",
                      slice.totalMs / rootTotal * 100.0);
        context.text(pct, pctRight - context.textWidth(pct, kTextScale), ly,
                     color, false, kTextScale);
    }
}

// F3+3: rolling FPS history graph (top-right corner).
void InGameScreen::renderFpsGraph(const DrawContext& context) {
    if (!context.fill || !context.text) return;
    constexpr int kGraphW = 240;
    constexpr int kGraphH = 48;
    const int gx = width_ - kGraphW - 8;
    const int gy = 8;
    context.fill(gx - 1, gy - 1, kGraphW + 2, kGraphH + 2, 0x90000000u);
    context.fill(gx, gy, kGraphW, kGraphH, 0x40000000u);

    constexpr double kMaxFps = 240.0;
    const std::size_t n = debugInstantFpsHistory_.size();
    for (std::size_t i = 0; i < n && i < static_cast<std::size_t>(kGraphW); ++i) {
        const double fps = std::clamp(debugInstantFpsHistory_[i], 0.0, kMaxFps);
        const int h = static_cast<int>(kGraphH * fps / kMaxFps);
        const int x = gx + kGraphW - 1 - static_cast<int>(i);
        const unsigned int color = fps >= 55.0 ? 0xff55ff55u
            : fps >= 30.0 ? 0xffffff55u : 0xffff5555u;
        context.fill(x, gy + kGraphH - h, 1, h, color);
    }
    context.text("FPS", gx + 4, gy + 4, 0xffffffffu, false, 1);
    if (n > 0) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0f", debugInstantFpsHistory_.back());
        context.text(buf, gx + kGraphW - 4 -
                     static_cast<int>(std::string(buf).size()) * 6,
                     gy + 4, 0xffffffffu, false, 1);
    }
}

bool InGameScreen::keyPressed(int key) {
    if (isPlayerDead()) return true; // Java DeathScreen captures all input
    if (key == GLFW_KEY_ESCAPE) {
        openPauseMenu();
        return true;
    }
    if (key == gameOptions_.keyInventory && gameOptions_.keyInventory >= 0) {
        openInventoryScreen();
        return true;
    }
    if (key == GLFW_KEY_T || key == GLFW_KEY_SLASH) {
        openChatScreen(key == GLFW_KEY_SLASH);
        return true;
    }
    if (key == GLFW_KEY_F) {
        // Java keySwapHands: PlayerActionC2SPacket SWAP_HELD_ITEMS swaps the
        // main-hand and off-hand stacks server-side; the inventory sync
        // confirms it.
        interactionManager_->swapHeldItems();
        return true;
    }
    if (key == GLFW_KEY_L) {
        // Java keyAdvancements (default L): open the advancement screen
        // directly over the game; closing it resumes play.
        auto self = shared_from_this();
        openAdvancementsScreen([this, self]() { openScreen_(self); });
        return true;
    }
    if (key == GLFW_KEY_Q) {
        // Java keyDrop: Q drops one of the held stack, Ctrl+Q drops it all.
        if (gameMode_ == "spectator") return true;
        interactionManager_->dropSelectedItem(
            window_.isKeyDown(GLFW_KEY_LEFT_CONTROL) ||
            window_.isKeyDown(GLFW_KEY_RIGHT_CONTROL));
        return true;
    }
    if (key == GLFW_KEY_F5) {
        // Cycle camera perspective: 0=first, 1=third-back, 2=third-front
        cameraPerspective_ = (cameraPerspective_ + 1) % 3;
        return true;
    }
    // F3 debug combos (Java Keyboard.processF3): the combo key's press is
    // consumed — it must not also trigger its normal binding (e.g. F3+D
    // strafe-right) — and F3 itself only toggles the debug HUD on release
    // when no combo fired (see the f3WasDown_ poll in tick()).
    const auto f3Combo = [&] {
        f3ComboUsed_ = true;
        f3SwallowedKeys_.insert(key);
    };
    // F3+B (Java debug hitboxes): toggle entity bounding-box rendering.
    if (key == GLFW_KEY_B && window_.isKeyDown(GLFW_KEY_F3)) {
        f3Combo();
        showEntityHitboxes_ = !showEntityHitboxes_;
        return true;
    }
    // F3+D (Java Keyboard.processF3): clear the visible chat history.
    if (key == GLFW_KEY_D && window_.isKeyDown(GLFW_KEY_F3)) {
        f3Combo();
        chatMessages_.clear();
        return true;
    }
    // "]" or F3+A: rebuild every chunk mesh client-side. Useful for chasing
    // stale/missing chunk geometry; touches no world data.
    if (key == GLFW_KEY_RIGHT_BRACKET ||
        (key == GLFW_KEY_A && window_.isKeyDown(GLFW_KEY_F3))) {
        if (key == GLFW_KEY_A) f3Combo();
        if (gameRenderer_) gameRenderer_->refreshAllChunks();
        return true;
    }
    // F3+1/2/3: convenience aliases (1.16 itself uses Shift/Alt+F3, handled
    // on F3 release in tick) for reduced debug info, profiler pie chart, and
    // FPS history graph. Must precede the hotbar 1-9 check.
    if (window_.isKeyDown(GLFW_KEY_F3)) {
        if (key == GLFW_KEY_1) {
            f3Combo();
            debugReducedInfo_ = !debugReducedInfo_;
            return true;
        }
        if (key == GLFW_KEY_2) {
            f3Combo();
            showProfilerPie_ = !showProfilerPie_;
            return true;
        }
        if (key == GLFW_KEY_3) {
            f3Combo();
            showFpsGraph_ = !showFpsGraph_;
            return true;
        }
        // Java handleProfilerKeyPress: digits 0-9 navigate profiler sections
        // while the chart is up — 0 pops back to the parent section, 1-9
        // select the Nth child of the currently displayed section.
        if (showProfilerPie_ &&
            key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
            f3Combo();
            const int digit = key - GLFW_KEY_0;
            if (digit == 0) {
                const std::size_t sep = debugPiePath_.find_last_of('\x1e');
                debugPiePath_.resize(
                    sep == std::string::npos ? 0 : sep);
            } else {
                const auto* node = profilerNodeAtPath(
                    debugPieTree_, debugPiePath_);
                const auto& kids =
                    node ? node->children : debugPieTree_.children;
                if (digit - 1 < static_cast<int>(kids.size())) {
                    if (!debugPiePath_.empty()) debugPiePath_ += '\x1e';
                    debugPiePath_ += kids[digit - 1].name;
                }
            }
            return true;
        }
        // With only the FPS graph up, digits still must not hit the hotbar
        // (Java reserves them whenever the profiler result exists).
        if (showFpsGraph_ && key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
            f3Combo();
            return true;
        }
    }
    // Hotbar slot selection (1-9 keys)
    if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        if (gameMode_ == "spectator") return true;
        int slot = key - GLFW_KEY_1;
        if (playerInventory_) {
            playerInventory_->setSelectedSlot(slot);
            // Java ClientPlayerInteractionManager.syncSelectedSlot.
            interactionManager_->syncSelectedSlot();
        }
        return true;
    }
    return false;
}

// Java GameRenderer.updateTargetedEntity's entity half (ProjectileUtil.
// rayTrace): nearest attackable entity within reach — remote players
// (capsule approximated as a chest-height sphere) and animals (bounding-box
// ray trace) — resolved to the network id the server knows it by.
std::optional<client::network::ClientPlayerInteractionManager::EntityHitResult>
InGameScreen::pickEntityTarget(double reach) const {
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
    double bestDist = reach;
    double bestHitX = 0.0, bestHitY = 0.0, bestHitZ = 0.0;
    double bestEntX = 0.0, bestEntY = 0.0, bestEntZ = 0.0;
    for (const auto& [id, remote] : remotePlayers_) {
        if (remote.dimension != dimension_) continue;
        const double cx = remote.x - eyeX;
        const double cy = (remote.y + 0.9) - eyeY;
        const double cz = remote.z - eyeZ;
        const double t = cx * dirX + cy * dirY + cz * dirZ;
        if (t < 0.0 || t > bestDist) continue;
        const double px = cx - dirX * t;
        const double py = cy - dirY * t;
        const double pz = cz - dirZ * t;
        if (px * px + py * py + pz * pz > 0.9 * 0.9) continue;
        bestDist = t;
        bestId = id;
        // Sphere approximation: the hit point is the ray's closest approach.
        bestHitX = eyeX + dirX * t;
        bestHitY = eyeY + dirY * t;
        bestHitZ = eyeZ + dirZ * t;
        bestEntX = remote.x;
        bestEntY = remote.y;
        bestEntZ = remote.z;
    }

    // The client predicts animals locally, so it can render "ghost" animals
    // the server never spawned. Only animals receiving fresh server position
    // updates are real — attacking a ghost would hit an unknown entity ID.
    const bool netFlowing = receivedEntityPositions_;
    const auto now = std::chrono::steady_clock::now();
    const Math::Vec3d start(eyeX, eyeY, eyeZ);
    const Math::Vec3d end(eyeX + dirX * reach, eyeY + dirY * reach,
                          eyeZ + dirZ * reach);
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
        const double dx = point->x - eyeX;
        const double dy = point->y - eyeY;
        const double dz = point->z - eyeZ;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance <= bestDist) {
            bestDist = distance;
            bestId = animal->getId();
            bestHitX = point->x;
            bestHitY = point->y;
            bestHitZ = point->z;
            bestEntX = animal->getX();
            bestEntY = animal->getY();
            bestEntZ = animal->getZ();
        }
    }
    if (bestId < 0) return std::nullopt;
    return client::network::ClientPlayerInteractionManager::EntityHitResult{
        bestId, bestDist, bestHitX, bestHitY, bestHitZ,
        bestEntX, bestEntY, bestEntZ};
}

bool InGameScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (gameMode_ == "spectator") return true;
    // Java MinecraftClient.handleInputEvents: raw mouse buttons are forwarded
    // to the interaction manager — doAttack on left click, doItemUse on
    // right click. All packet logic lives in ClientPlayerInteractionManager.
    if (button == 0) {
        interactionManager_->doAttack();
        return true;
    }
    if (button == 1) {
        interactionManager_->doItemUse();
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
        // Java ClientPlayerInteractionManager.syncSelectedSlot.
        interactionManager_->syncSelectedSlot();
    }
    return true;
}

bool InGameScreen::mouseReleased(double, double, int button) {
    // Java: releasing the use button stops item use (eating/drinking);
    // releasing the attack button cancels an in-progress block break.
    if (button == 1) {
        interactionManager_->onUseReleased();
        return true;
    }
    if (button != 0) return false;
    interactionManager_->onAttackReleased();
    return true;
}

bool InGameScreen::isEntityChunkReady(double x, double z) const {
    return clientWorld_ && clientWorld_->isChunkColumnLoaded(x, z);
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
        animal->setBurnDamageEnabled(false);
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
    auto chatScreenWeak = std::make_shared<std::weak_ptr<ChatScreen>>();
    auto openChatLink = [this, inGameScreen, chatScreenWeak](const std::string& url) {
        if (!gameOptions_.chatLinks) return;
        auto openUrl = [url] { openChatUrl(url); };
        if (!gameOptions_.chatLinksPrompt) {
            openUrl();
            return;
        }
        auto confirm = std::make_shared<ConfirmScreen>(
            translated("chat.link.confirm"), url,
            translated("chat.link.open"), translated("gui.no"),
            [this, inGameScreen, chatScreenWeak, url](bool confirmed) {
                if (confirmed) openChatUrl(url);
                if (auto chatScreen = chatScreenWeak->lock()) {
                    if (openScreen_) openScreen_(chatScreen);
                } else if (openScreen_) {
                    openScreen_(inGameScreen);
                }
            });
        if (openScreen_) openScreen_(confirm);
    };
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
        },
        openChatLink
    );
    *chatScreenWeak = chatScreen;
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
    // Baked light bleeds up to 15 blocks, so a block edit can relight any
    // chunk within one chunk radius — rebuild the full 3x3 neighbourhood
    // (deduped by the dirty sets) or torches placed mid-chunk would leave
    // neighbouring chunks dark until their next unrelated rebuild.
    if (gameOptions_.dynamicLighting) markChunkAndAdjacentChunksDirty(chunkX, chunkZ);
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
                  // Craft indices 41-45 are the 2x2 crafting grid (41 = result,
        // 42-45 = grid): on the private protocol they sync through
        // SetCraftingSlotC2SPacket slots 9-12 (the table uses 0-8).
        if (slot >= inventory::PlayerInventory::SLOT_COUNT && slot <= 45) {
            if (slot == inventory::PlayerInventory::SLOT_COUNT) return; // result is server-owned
            auto packet = std::make_shared<network::packet::c2s::play::SetCraftingSlotC2SPacket>();
            packet->slot = slot - inventory::PlayerInventory::SLOT_COUNT - 1 + 9;
            packet->stack = stack;
            if (integratedClient_) {
                integratedClient_->getNetworkHandler()->sendPacket(packet);
            }
            return;
        }
        auto packet = std::make_shared<network::packet::c2s::play::SetInventorySlotC2SPacket>();
                  packet->slot = slot;
                  packet->stack = stack;
                  if (integratedClient_) {
                      integratedClient_->getNetworkHandler()->sendPacket(packet);
                  }
              });
    // Private protocol: the cursor stack is screen-local, so closing with a
    // held stack (Java Container.close) or pressing Q on a slot (Java
    // SlotActionType.THROW) sends a DropItemStack packet that spawns the
    // item entity server-side. On the Java protocol the server tracks the
    // cursor itself (ClickWindow/GuiClose), so this stays empty.
    auto onDropStack = remoteJava
        ? Client::Gui::Screens::InGame::AbstractInventoryScreen::DropStackCallback()
        : Client::Gui::Screens::InGame::AbstractInventoryScreen::DropStackCallback(
              [this](const inventory::ItemStack& stack) {
                  if (stack.isEmpty() || !integratedClient_) return;
                  auto packet = std::make_shared<
                      network::packet::c2s::play::DropItemStackC2SPacket>();
                  packet->stack = stack;
                  integratedClient_->getNetworkHandler()->sendPacket(packet);
              });
    auto onClose = [this, self, remoteJava]() {
        // Java ClientPlayerEntity.closeContainer sends GuiClose even for
        // the player inventory (syncId 0) so the server can drop its
        // cursor stack. The private server has no cursor state.
        if (remoteJava && integratedClient_) {
            auto closePacket = std::make_shared<
                network::packet::c2s::play::CloseContainerC2SPacket>();
            closePacket->syncId = 0;
            integratedClient_->getNetworkHandler()->sendPacket(closePacket);
        }
        openScreen_(self);
    };

    // Java protocol: the player inventory is container 0 — clicks go out as
    // ClickWindow with internal indices mapped to Java window slots.
    Client::Gui::Screens::InGame::AbstractInventoryScreen::SlotClickCallback onSlotClick;
    if (remoteJava) {
        onSlotClick = [this](int internalSlot, int button, int actionType,
                             const inventory::ItemStack& carried) {
            const int javaSlot = internalSlot == -999
                ? -999
                : network::java::internalPlayerSlotToJava(internalSlot);
            if (!integratedClient_ || javaSlot < -999) return;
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
        if (remoteJava) {
            // Java CreativeInventoryScreen never sends ClickWindow: clicks
            // run against the client-side CreativeScreenHandler and every
            // changed player-inventory slot is mirrored to the server via
            // CreativeInventoryActionC2SPacket (our SetInventorySlotC2SPacket
            // -> Java 0x27 -> ServerPlayNetworkHandler.onCreativeInventoryAction
            // -> playerScreenHandler.setStackInSlot). Cursor-stack changes are
            // client-local, exactly like Java's playerInventory.cursorStack;
            // drops (outside click / Q / screen close) go out as slot -1.
            auto creativeSlotChanged =
                Client::Gui::Screens::InGame::AbstractInventoryScreen::
                    SlotChangedCallback(
                    [this](int slot, const inventory::ItemStack& stack) {
                        if (slot < 0 ||
                            slot >= inventory::PlayerInventory::SLOT_COUNT ||
                            !integratedClient_) {
                            return;
                        }
                        auto packet = std::make_shared<
                            network::packet::c2s::play::SetInventorySlotC2SPacket>();
                        packet->slot = slot;
                        packet->stack = stack;
                        integratedClient_->getNetworkHandler()->sendPacket(packet);
                    });
            auto creativeDropStack =
                Client::Gui::Screens::InGame::AbstractInventoryScreen::
                    DropStackCallback(
                    [this](const inventory::ItemStack& stack) {
                        if (stack.isEmpty() || !integratedClient_) return;
                        auto packet = std::make_shared<
                            network::packet::c2s::play::SetInventorySlotC2SPacket>();
                        packet->slot = -1; // Java CreativeInventoryAction drop
                        packet->stack = stack;
                        integratedClient_->getNetworkHandler()->sendPacket(packet);
                    });
            openScreen_(std::make_shared<
                Client::Gui::Screens::InGame::CreativeInventoryScreen>(
                playerInventory_, creativeSlotChanged, onClose,
                Client::Gui::Screens::InGame::AbstractInventoryScreen::
                    SlotClickCallback(),
                creativeDropStack));
        } else {
            openScreen_(std::make_shared<
                Client::Gui::Screens::InGame::CreativeInventoryScreen>(
                playerInventory_, onSlotChanged, onClose, onSlotClick,
                onDropStack));
        }
    } else {
        // The 2x2 crafting grid is shown on both protocols: Java syncs it
        // through container-0 slot updates, the private protocol through
        // SetCraftingSlot/CraftingResult packets (slots 9-12).
        Client::Gui::Screens::InGame::InventoryScreen::CraftDoneCallback onCraftDone;
        if (!remoteJava) {
            onCraftDone = [this](const std::string& recipeId) {
                if (recipeId.empty() || !integratedClient_) return;
                auto packet = std::make_shared<
                    network::packet::c2s::play::CraftResultC2SPacket>();
                packet->recipeId = recipeId;
                integratedClient_->getNetworkHandler()->sendPacket(packet);
            };
        }
        openScreen_(std::make_shared<Client::Gui::Screens::InGame::InventoryScreen>(
            playerInventory_, onSlotChanged, onClose, onSlotClick, onDropStack,
            &playerCraftState_, onCraftDone));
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

void InGameScreen::openAdvancementsScreen(std::function<void()> backHandler) {
    if (!openScreen_) return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    openScreen_(std::make_shared<Client::Gui::AdvancementsScreen>(
        advancementStore_, gameOptions_.guiScale, std::move(backHandler),
        [this, self](bool hasTab, const std::string& tabId) {
            if (!integratedClient_ || !integratedClient_->getNetworkHandler() ||
                !integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol())
                return;
            auto packet = std::make_shared<
                network::packet::c2s::play::AdvancementTabC2SPacket>();
            if (hasTab) {
                packet->action =
                    network::packet::c2s::play::AdvancementTabC2SPacket::Action::OPENED_TAB;
                packet->tabId = tabId;
            } else {
                packet->action =
                    network::packet::c2s::play::AdvancementTabC2SPacket::Action::CLOSED_SCREEN;
            }
            integratedClient_->getNetworkHandler()->sendPacket(packet);
        }));
}

void InGameScreen::openPauseMenu() {
    if (!openScreen_) return;
    window_.setCursorLocked(false);

    auto self = shared_from_this();
    const bool remoteJava = integratedClient_ &&
        integratedClient_->getNetworkHandler() &&
        integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol();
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
        },
        /* advancements */ [this, self]() {
            // Java's pause-menu advancements screen returns to the game on
            // close; this client keeps the pause-menu convention used by
            // StatsScreen/SettingsScreen instead.
            openAdvancementsScreen([this, self]() { openPauseMenu(); });
        },
        /* stats */ [this, self]() {
            // Java StatsScreen's parent is the pause menu — "Done" returns
            // here by recreating it. The back handler must capture `self`:
            // opening this screen destroys the pause menu, and without a
            // shared_ptr ref the InGameScreen would be destroyed with it
            // (activeInGameScreen_ is only a weak_ptr) — closing Stats would
            // then call back into a dead object (bad_weak_ptr).
            openScreen_(std::make_shared<StatsScreen>(
                [this, self]() { openPauseMenu(); },
                [this, self]() {
                    if (!integratedClient_ || !integratedClient_->getNetworkHandler() ||
                        !integratedClient_->getNetworkHandler()->usesVanillaJavaProtocol())
                        return;
                    auto packet = std::make_shared<
                        network::packet::c2s::play::ClientCommandC2SPacket>();
                    packet->mode = network::packet::c2s::play::ClientCommandC2SPacket::Mode::REQUEST_STATS;
                    integratedClient_->getNetworkHandler()->sendPacket(packet);
                }));
        },
        /* feedback */ GameMenuScreen::Action{},
        /* reportBugs */ GameMenuScreen::Action{},
        /* shareToLan */ GameMenuScreen::Action{},
        remoteJava ? translated("menu.disconnect") : translated("menu.returnToMenu"),
        gameOptions_.guiScale,
        !remoteJava
    );
    openScreen_(menu);
}

} // namespace Client::Gui
