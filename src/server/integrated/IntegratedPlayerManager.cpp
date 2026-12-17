#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/FireballEntity.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "item/PotionBrewing.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "server/command/BlockNames.h"
#include "block/BlockClass.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "village/PointOfInterest.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "world/ChestLoot.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureManager.h"
#include "world/gen/BiomeRegistry.h"
#include "world/structure/VillageGenerator.h"
#include "server/command/GameRule.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"
#include "world/WorldSaveHandler.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ::network::packet::s2c::play;

namespace server {


void IntegratedServer::respawnPlayer() {
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (playerVitals_.health > 0.0f) return;
    }
    // Java PlayerManager.respawnPlayer is called with DimensionType.OVERWORLD
    // hardcoded on PERFORM_RESPAWN: death always sends you back to the
    // Overworld spawn, never the Nether (beds can't be placed there anyway).
    // Dying while mounted leaves playerVehicleId_ set — without this the
    // respawned player stays "riding" the old vehicle and every
    // VehicleMove/seat sync yanks them back to it (the rubber-band loop).
    dismountVehicle();
    double respawnX = saveSpawnX_ + 0.5;
    double respawnY = saveSpawnY_;
    double respawnZ = saveSpawnZ_ + 0.5;
    bool usedRespawnAnchor = false;
    if (playerDimension_ == ::world::Dimension::Nether && anchorRespawnValid_) {
        if (serverWorld_) {
            const std::uint16_t anchorId = serverWorld_->getBlock(
                anchorRespawnX_, anchorRespawnY_, anchorRespawnZ_);
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(anchorId));
            int charges = 0;
            const std::size_t chargePos = key.find("charges=");
            if (key.find("charges=") != std::string::npos) {
                try { charges = std::stoi(key.substr(chargePos + 8)); }
                catch (...) { charges = 0; }
            }
            if (block::Blocks::fromRawId(anchorId).name == "minecraft:respawn_anchor" && charges > 0) {
                respawnX = anchorRespawnX_ + 0.5;
                respawnY = anchorRespawnY_ + 1.0;
                respawnZ = anchorRespawnZ_ + 0.5;
                usedRespawnAnchor = true;

                std::unordered_map<std::string, std::string> props;
                props["charges"] = std::to_string(charges - 1);
                const std::uint16_t depleted = static_cast<std::uint16_t>(
                    block::Blocks::stateId("minecraft:respawn_anchor", props));
                serverWorld_->setBlock(anchorRespawnX_, anchorRespawnY_, anchorRespawnZ_, depleted);
                sendBlockUpdate(anchorRespawnX_, anchorRespawnY_, anchorRespawnZ_,
                                depleted, ::world::Dimension::Nether);
            } else {
                anchorRespawnValid_ = false;
            }
        }
    }
    const bool dimensionSwitch = playerDimension_ != ::world::Dimension::Overworld;
    (void)usedRespawnAnchor;
    // Java PlayerManager.respawnPlayer: the spawn point is resolved to a
    // safe standable position (bed wake-up spot or nearby dry land) and
    // the player box is lifted out of any residual collision — the stored
    // Y is only a hint since terrain may have changed since it was set.
    findSafeSpawnPosition(worldFor(::world::Dimension::Overworld),
                          respawnX, respawnY, respawnZ);
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerVitals_.maxHealth = 20.0f; // base before HEALTH_BOOST is cleared
        playerVitals_.health = playerVitals_.maxHealth;
        // Java respawn: a fresh ServerPlayerEntity gets default
        // HungerManager state (foodLevel 20, saturation 5).
        hungerManager_ = entity::player::HungerManager{};
        syncFoodVitalsLocked();
        playerVitals_.air = 300;
        playerX_ = respawnX;
        playerY_ = respawnY;
        playerZ_ = respawnZ;
        playerYaw_ = 0.0f;
        playerPitch_ = 0.0f;
        playerOnGround_ = false;
        fallDistance_ = 0.0;
        // Java: the respawned ServerPlayerEntity starts with no status
        // effects — clear the list plus the absorption/health-boost
        // bonuses they granted.
        playerEffects_.clear();
        absorptionAmount_ = 0.0f;
        absorptionBonus_ = 0.0f;
        maxHealthBonus_ = 0.0f;
        // Java respawns a fresh ServerPlayerEntity — the hurt-resistant
        // timer, last-damage tracking, and remaining fire ticks reset
        // with it (ServerPlayerEntity.copyFrom doesn't copy fire).
        hurtResistantTime_ = 0;
        lastDamage_ = 0.0f;
        playerFireTicks_ = 0;
        effectsDirty_ = true;
    }
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        // Java drops inventory on death only when keepInventory is off; our
        // worlds always keep it (singleplayer default).
    }
    auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
    packet->x = respawnX;
    packet->y = respawnY;
    packet->z = respawnZ;
    packet->yaw = 0.0f;
    packet->pitch = 0.0f;
    packet->teleportId = armTeleportConfirm();
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            if (dimensionSwitch) {
                // Same order as portal travel: the client swaps its world
                // snapshot on DimensionChange before the teleport lands.
                auto dimensionPacket =
                    std::make_shared<::network::packet::s2c::play::DimensionChangeS2CPacket>();
                dimensionPacket->dimension = ::world::dimensionName(::world::Dimension::Overworld);
                networkHandler_->sendPacket(dimensionPacket);
            }
            networkHandler_->sendPacket(packet);
        }
    }
    if (dimensionSwitch) {
        setActiveDimension(::world::Dimension::Overworld);
    } else {
        // Respawn can be far from the death position — stream the area
        // explicitly like /tp does.
        lastStreamChunkX_ = static_cast<int>(std::floor(respawnX / 16.0));
        lastStreamChunkZ_ = static_cast<int>(std::floor(respawnZ / 16.0));
        requestChunksAroundPlayer(respawnX, respawnZ, lastViewDistance_);
    }
    sendVitalsUpdate();
}



std::uint32_t IntegratedServer::armTeleportConfirm() {
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    const std::uint32_t id = nextTeleportId_++;
    awaitingTeleportId_ = static_cast<std::int32_t>(id);
    awaitingTeleportAt_ = std::chrono::steady_clock::now();
    return id;
}



void IntegratedServer::setSavedPlayer(std::string playerUuid, double x, double y, double z,
                                      float yaw, float pitch, bool onGround,
                                      ::world::Dimension dimension) {
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        savePlayerUuid_ = std::move(playerUuid);
    }
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = x;
        playerY_ = y;
        playerZ_ = z;
        playerYaw_ = yaw;
        playerPitch_ = pitch;
        playerOnGround_ = onGround;
    }
    // Restore the dimension the player last saved in (Java player NBT
    // Dimension tag) and stream that dimension's chunks around them.
    {
        playerDimension_ = dimension;
        serverWorld_ = worldFor(dimension);
        chunkManager_ = chunkManagerFor(dimension);
        requestChunksAroundPlayer(x, z, lastViewDistance_);
    }
    // The End dragon fight is initialized in loadPersistedEntities,
    // after saved entities are restored — running it here would race the
    // entity load and spawn a duplicate dragon / regenerate the fountain.
}



void IntegratedServer::loadSavedInventory(const ::world::SavedPlayerPosition& saved) {
    // unique_lock (not lock_guard) so the inventory mutex can be released
    // before the sync sends — sendEffectsUpdate takes playerStateMutex_,
    // and damage paths take it in the opposite order (playerState ->
    // inventory via reduceDamageByArmor).
    std::unique_lock<std::mutex> lock(inventoryMutex_);
    for (const ::world::SavedInventoryItem& item : saved.inventory) {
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
        stack.potionType = item.potionType;
        stack.customPotionColor = item.customPotionColor;
        stack.customPotionEffects =
            inventory::decodeCustomPotionEffects(item.customPotionEffects);
        stack.fireworkFlight = item.fireworkFlight;
        stack.fireworkExplosions =
            inventory::decodeFireworkExplosions(item.fireworkExplosions);
        playerInventory_.setSlotByIndex(item.slot, stack);
    }
    playerInventory_.setSelectedSlot(
        std::clamp(saved.selectedSlot, 0, inventory::PlayerInventory::HOTBAR_SIZE - 1));
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        experienceProgress_ = saved.experienceProgress;
        experienceLevel_ = saved.experienceLevel;
        totalExperience_ = saved.totalExperience;
        // Java player NBT vitals + ActiveEffects restoration.
        playerVitals_.health = std::max(0.0f, saved.health);
        playerVitals_.air = std::clamp(saved.air, 0, 300);
        // Java HungerManager.fromTag + PlayerAbilities.deserialize.
        hungerManager_.setFoodLevel(std::clamp(saved.foodLevel, 0, 20));
        hungerManager_.setSaturationLevel(std::max(0.0f, saved.saturation));
        hungerManager_.setExhaustion(std::max(0.0f, saved.foodExhaustionLevel));
        hungerManager_.setFoodTickTimer(saved.foodTickTimer);
        playerAbilities_.invulnerable = saved.abilitiesInvulnerable;
        playerAbilities_.flying = saved.abilitiesFlying;
        playerAbilities_.allowFlying = saved.abilitiesAllowFlying;
        playerAbilities_.creativeMode = saved.abilitiesCreativeMode;
        playerAbilities_.allowModifyWorld = saved.abilitiesAllowModifyWorld;
        playerAbilities_.setFlySpeed(saved.abilitiesFlySpeed);
        playerAbilities_.setWalkSpeed(saved.abilitiesWalkSpeed);
        syncFoodVitalsLocked();
        // Java PlayerEntity.setFireTicks: invulnerable players are
        // clamped to <=1 on load too.
        playerFireTicks_ = std::max(0, saved.fireTicks);
        if (playerAbilities_.invulnerable)
            playerFireTicks_ = std::min(playerFireTicks_, 1);
        absorptionAmount_ = std::max(0.0f, saved.absorptionAmount);
        // Java ServerPlayerEntity.seenCredits (player NBT).
        seenCredits_ = saved.seenCredits;
        effect::clear(playerEffects_);
        for (const auto& e : saved.activeEffects) {
            const auto id = static_cast<effect::Id>(e.id);
            if (effect::name(id).empty() ||
                effect::name(id) == "unknown" ||
                effect::isInstant(id)) continue;
            playerEffects_.push_back(
                {id, e.amplifier, e.durationTicks,
                 e.durationTicks > 0 ? e.durationTicks : 0});
        }
        // Recompute attribute bonuses granted by restored effects
        // (absorption hearts / health boost max health).
        absorptionBonus_ = 0.0f;
        maxHealthBonus_ = 0.0f;
        for (const auto& e : playerEffects_) {
            if (e.id == effect::Id::ABSORPTION)
                absorptionBonus_ += 4.0f * (e.amplifier + 1);
            else if (e.id == effect::Id::HEALTH_BOOST)
                maxHealthBonus_ += 4.0f * (e.amplifier + 1);
        }
        playerVitals_.maxHealth = 20.0f + maxHealthBonus_;
        playerVitals_.health =
            std::min(playerVitals_.health, playerVitals_.maxHealth);
        absorptionAmount_ =
            std::min(absorptionAmount_, absorptionBonus_);
        effectsDirty_ = true;
    }
    lock.unlock();
    sendExperienceUpdate();
    sendEffectsUpdate();
}

} // namespace server
