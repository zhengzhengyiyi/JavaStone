#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "util/text/TextPackage.h"
#include "entity/BoatEntity.h"
#include "entity/HorseEntity.h"
#include "entity/EndCrystalEntity.h"
#include "entity/ItemFrameEntity.h"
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
#include "network/packet/EntityBeamTargetS2CPacket.h"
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

void IntegratedServer::savePersistedEntities() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        std::vector<::world::SavedEntity> entities;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& [id, animal] : animals_) {
                if (!animal || animal->isDead() ||
                    animal->getDimension() != dimension) continue;
                const auto* type = animal->getType();
                if (!type || type->identifier.empty() ||
                    type->identifier == "minecraft:small_fireball") continue;
                ::world::SavedEntity saved;
                saved.id = id;
                saved.identifier = type->identifier;
                saved.x = animal->getX();
                saved.y = animal->getY();
                saved.z = animal->getZ();
                saved.yaw = animal->getYaw();
                saved.pitch = animal->getPitch();
                saved.health = animal->getHealth();
                saved.onGround = animal->isOnGround();
                if (const auto* boat =
                        dynamic_cast<const entity::BoatEntity*>(animal.get())) {
                    saved.boatType = boat->getBoatType();
                }
                if (const auto* horse =
                        dynamic_cast<const entity::HorseEntity*>(animal.get())) {
                    saved.entityVariant = horse->getVariant();
                } else if (type->identifier == "minecraft:piglin") {
                    saved.entityVariant = animal->getVariant();
                }
                if (const auto* crystal = dynamic_cast<
                        const entity::EndCrystalEntity*>(animal.get())) {
                    saved.crystalShowBottom = crystal->getShowBottom() ? 1 : 0;
                    saved.crystalInvulnerable = crystal->isInvulnerable();
                    if (const auto& beam = crystal->getBeamTarget()) {
                        saved.crystalHasBeam = true;
                        saved.crystalBeamX = (*beam)[0];
                        saved.crystalBeamY = (*beam)[1];
                        saved.crystalBeamZ = (*beam)[2];
                    }
                }
                if (const auto* frame = dynamic_cast<
                        const entity::ItemFrameEntity*>(animal.get())) {
                    saved.frameFacing = frame->getFacing();
                    saved.frameRotation = frame->getRotation();
                    if (frame->hasItem()) {
                        if (const auto* def = inventory::ItemRegistry::byId(
                                frame->getHeldItemId()))
                            saved.frameItem = def->identifier;
                        saved.frameItemCount = frame->getHeldCount();
                    }
                }
                if (type->identifier == "minecraft:villager") {
                    const auto tit = villagerTrades_.find(id);
                    if (tit != villagerTrades_.end()) {
                        const auto& vs = tit->second;
                        saved.villager = true;
                        saved.villagerType = static_cast<int>(vs.type);
                        saved.villagerProfession =
                            static_cast<int>(vs.profession);
                        saved.villagerLevel = vs.level;
                        saved.villagerExperience = vs.experience;
                        saved.villagerOfferUses = vs.offerUses;
                    }
                }
                entities.push_back(std::move(saved));
            }
        }
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (const auto& entry : droppedItems_) {
                if (!entry.item || entry.dimension != dimension) continue;
                ::world::SavedEntity saved;
                saved.id = entry.item->getId();
                saved.identifier = "minecraft:item";
                saved.item = true;
                saved.itemId = entry.item->getItemId();
                saved.count = entry.item->getCount();
                if (const auto* def = inventory::ItemRegistry::byId(saved.itemId)) {
                    saved.itemIdentifier = def->identifier;
                }
                saved.x = entry.item->getX();
                saved.y = entry.item->getY();
                saved.z = entry.item->getZ();
                saved.yaw = entry.item->getYaw();
                saved.pitch = entry.item->getPitch();
                saved.onGround = entry.item->isOnGround();
                entities.push_back(std::move(saved));
            }
        }
        handler->saveEntities(dimension, entities);
    }
    // Java EnderDragonFight.toTag -> data/end_dragon_fight.dat.
    {
        ::world::WorldSaveHandler::SavedDragonFight fight;
        fight.dragonKilled = dragonKilled_;
        fight.previouslyKilled = dragonKilledBefore_;
        fight.exitPortalY = endFountainPosY_;
        fight.gateways = endGatewayOrder_;
        fight.crystalsSeeded = crystalsSeeded_;
        handler->saveDragonFight(fight);
    }
    savePersistedChests();
    savePersistedFurnaces();
    savePersistedBrewing();
}



void IntegratedServer::loadPersistedEntities() {
    if (entitiesLoaded_) return;
    entitiesLoaded_ = true;
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;

    // Java EnderDragonFight readFromNbt — restores DragonKilled,
    // PreviouslyKilled, exitPortalLocation.y and the remaining gateway
    // indices before any End logic runs.
    {
        ::world::WorldSaveHandler::SavedDragonFight fight;
        if (handler->loadDragonFight(fight)) {
            dragonKilled_ = fight.dragonKilled;
            dragonKilledBefore_ = fight.previouslyKilled;
            endFountainPosY_ = fight.exitPortalY;
            if (!fight.gateways.empty()) endGatewayOrder_ = fight.gateways;
            crystalsSeeded_ = fight.crystalsSeeded;
            dragonFightDataLoaded_ = true;
        }
    }

    double px = 0.0, pz = 0.0;
    ::world::Dimension playerDim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; pz = playerZ_;
        playerDim = playerDimension_;
    }
    // Java only sends entity spawn packets for entities near the player;
    // 10 chunks matches the client's passive-animal spawn radius.
    constexpr double spawnRadiusSquared = 160.0 * 160.0;
    std::vector<std::shared_ptr<::network::packet::s2c::play::EntitySpawnS2CPacket>> animalPackets;
    std::vector<std::shared_ptr<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>> itemPackets;
    std::vector<std::pair<int, std::string>> entityVariants;

    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedEntity& saved : handler->loadEntities(dimension)) {
            const double dx = saved.x - px, dz = saved.z - pz;
            // Java's dragon/crystals have boss-scale tracking — always
            // spawn them for the player's dimension regardless of range.
            const bool fightEntity =
                saved.identifier == "minecraft:ender_dragon" ||
                saved.identifier == "minecraft:ender_crystal";
            const bool nearPlayer = dimension == playerDim &&
                (fightEntity || dx * dx + dz * dz <= spawnRadiusSquared);
            if (saved.item) {
                int itemId = saved.itemId;
                if (!inventory::ItemRegistry::byId(itemId) &&
                    !saved.itemIdentifier.empty()) {
                    if (const auto* def =
                            inventory::ItemRegistry::byIdentifier(saved.itemIdentifier)) {
                        itemId = def->id;
                    }
                }
                if (itemId <= 0) continue;
                auto item = std::make_shared<entity::ItemEntity>(
                    saved.id, itemId, saved.count, saved.x, saved.y, saved.z);
                item->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
                {
                    std::lock_guard<std::mutex> lock(droppedItemsMutex_);
                    droppedItems_.push_back({item, dimension});
                }
                if (nearPlayer) {
                    auto packet = std::make_shared<
                        ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
                    packet->entityId = saved.id;
                    packet->itemId = itemId;
                    packet->count = saved.count;
                    packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
                    packet->dimension = static_cast<int>(dimension);
                    itemPackets.push_back(std::move(packet));
                }
                continue;
            }
            const int typeId = ::entity::EntityTypes::idForIdentifier(saved.identifier);
            if (typeId < 0) continue;
            const bool isCrystal = saved.identifier == "minecraft:ender_crystal";
            // Persisted ShowBottom wins; pre-field saves recompute it.
            const bool showBottom = isCrystal &&
                (saved.crystalShowBottom >= 0
                     ? saved.crystalShowBottom != 0
                     : crystalShowBottom(dimension, saved.x, saved.y, saved.z));
            // EntityTypes::createEntity restores the concrete subclass —
            // boats must come back as BoatEntity or boarding/physics
            // silently stop working after a reload.
            auto animal = ::entity::EntityTypes::createEntity(
                typeId, saved.id, saved.x, saved.y, saved.z);
            if (isCrystal) {
                if (auto* crystal =
                        dynamic_cast<entity::EndCrystalEntity*>(animal.get()))
                    crystal->setShowBottom(showBottom);
            }
            if (auto* boat =
                    dynamic_cast<entity::BoatEntity*>(animal.get())) {
                if (!saved.boatType.empty()) {
                    boat->setBoatType(saved.boatType);
                    boat->setVariant(saved.boatType);
                }
            }
            if (auto* horse =
                    dynamic_cast<entity::HorseEntity*>(animal.get())) {
                if (!saved.entityVariant.empty()) {
                    horse->setVariant(saved.entityVariant);
                    horse->parseVariantFields();
                }
            } else if (saved.identifier == "minecraft:piglin" &&
                       !saved.entityVariant.empty()) {
                animal->setVariant(saved.entityVariant);
            }
            if (auto* frame =
                    dynamic_cast<entity::ItemFrameEntity*>(animal.get())) {
                if (saved.frameFacing >= 0) {
                    frame->setFacing(saved.frameFacing);
                } else {
                    frame->setFacingFromAngles(saved.yaw, saved.pitch);
                }
                if (!saved.frameItem.empty()) {
                    if (const auto* def = inventory::ItemRegistry::
                            byIdentifier(saved.frameItem))
                        frame->setHeldItem(def->id,
                                           std::max(1, saved.frameItemCount),
                                           -1);
                }
                if (saved.frameRotation > 0)
                    frame->setRotation(saved.frameRotation);
            }
            animal->setDimension(dimension);
            animal->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
            if (saved.health >= 0.0f) animal->setHealth(saved.health);
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                animals_.emplace(saved.id, std::move(animal));
                if (saved.villager) {
                    village::VillagerTradeState vs;
                    vs.type = static_cast<village::VillagerType>(
                        std::clamp(saved.villagerType, 0, 6));
                    vs.profession = static_cast<village::VillagerProfession>(
                        std::clamp(saved.villagerProfession, 0, 14));
                    vs.level = std::clamp(saved.villagerLevel, 1,
                                          village::kVillagerMaxLevel);
                    vs.experience = std::max(0, saved.villagerExperience);
                    vs.offerUses = saved.villagerOfferUses;
                    if (vs.offerUses.empty())
                        vs.offerUses.assign(village::offerUsesSize(
                            vs.profession, vs.level), 0);
                    villagerTrades_.emplace(saved.id, std::move(vs));
                    if (nearPlayer) {
                        const auto& vs = villagerTrades_.at(saved.id);
                        entityVariants.emplace_back(saved.id,
                            std::string(village::typeSkinName(vs.type)) + "/" +
                            village::professionSkinName(vs.profession) + "/" +
                            std::to_string(vs.level));
                    }
                }
                if (nearPlayer && !saved.boatType.empty()) {
                    // Boat wood type -> hull texture, same channel as
                    // villager skins (EntityVariantS2CPacket).
                    entityVariants.emplace_back(saved.id, saved.boatType);
                }
                if (nearPlayer && !saved.entityVariant.empty()) {
                    // Horse cosmetics or Piglin weapon loadout.
                    entityVariants.emplace_back(saved.id,
                                                saved.entityVariant);
                }
            }
            if (nearPlayer) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = saved.id;
                packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
                packet->entityData = typeId;
                packet->dimension = static_cast<int>(dimension);
                packet->showBottom = showBottom;
                animalPackets.push_back(std::move(packet));
            }
        }
    }
    if (!animalPackets.empty() || !itemPackets.empty() ||
        !entityVariants.empty()) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            for (const auto& packet : animalPackets) networkHandler_->sendPacket(packet);
            for (const auto& packet : itemPackets) networkHandler_->sendPacket(packet);
            for (const auto& [id, skin] : entityVariants) {
                auto variant = std::make_shared<
                    ::network::packet::s2c::play::EntityVariantS2CPacket>();
                variant->entityId = id;
                variant->variant = skin;
                networkHandler_->sendPacket(variant);
            }
        }
    }
    // A restored dragon continues its fight: boss bar re-add happens in
    // ensureEndDragonFight when the player enters the End. Run it now
    // (entities are loaded) so a rejoin straight into the End doesn't
    // spawn a duplicate dragon or regenerate the fountain.
    if (playerDimension_ == ::world::Dimension::End) ensureEndDragonFight();
    loadPersistedChests();
    loadPersistedFurnaces();
    loadPersistedBrewing();
}



void IntegratedServer::spawnImportedChunkEntities(
    const std::vector<::world::SavedEntity>& entities,
    ::world::Dimension dimension, int chunkX, int chunkZ) {
    if (entities.empty()) return;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        if (!importedEntityChunks_.emplace(
                static_cast<int>(dimension), chunkX, chunkZ).second) {
            return;
        }
    }
    for (const ::world::SavedEntity& saved : entities) {
        if (saved.item) {
            int itemId = saved.itemId;
            if (!inventory::ItemRegistry::byId(itemId) &&
                !saved.itemIdentifier.empty()) {
                if (const auto* def =
                        inventory::ItemRegistry::byIdentifier(saved.itemIdentifier)) {
                    itemId = def->id;
                }
            }
            if (itemId <= 0) continue;
            std::int32_t entityId;
            {
                std::lock_guard<std::mutex> lock(droppedItemsMutex_);
                entityId = nextDroppedItemId_++;
            }
            auto item = std::make_shared<entity::ItemEntity>(
                entityId, itemId, saved.count, saved.x, saved.y, saved.z);
            item->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
            {
                std::lock_guard<std::mutex> lock(droppedItemsMutex_);
                droppedItems_.push_back({item, dimension});
            }
            auto packet = std::make_shared<
                ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
            packet->entityId = entityId;
            packet->itemId = itemId;
            packet->count = saved.count;
            packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
            packet->dimension = static_cast<int>(dimension);
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(packet);
            continue;
        }
        const int typeId = ::entity::EntityTypes::idForIdentifier(saved.identifier);
        if (typeId < 0) continue;
        const bool isCrystal = saved.identifier == "minecraft:ender_crystal";
        // Persisted ShowBottom wins; pre-field saves recompute it.
        const bool showBottom = isCrystal &&
            (saved.crystalShowBottom >= 0
                 ? saved.crystalShowBottom != 0
                 : crystalShowBottom(dimension, saved.x, saved.y, saved.z));
        std::int32_t entityId = 0;
        std::string villagerSkin;
        std::string boatType;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            entityId = 2000000000;
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            auto animal = ::entity::EntityTypes::createEntity(
                typeId, entityId, saved.x, saved.y, saved.z);
            if (isCrystal) {
                if (auto* crystal =
                        dynamic_cast<entity::EndCrystalEntity*>(animal.get())) {
                    crystal->setShowBottom(showBottom);
                    crystal->setInvulnerable(saved.crystalInvulnerable);
                    if (saved.crystalHasBeam)
                        crystal->setBeamTarget(saved.crystalBeamX,
                                               saved.crystalBeamY,
                                               saved.crystalBeamZ);
                }
            }
            if (auto* boat =
                    dynamic_cast<entity::BoatEntity*>(animal.get())) {
                if (!saved.boatType.empty()) {
                    boat->setBoatType(saved.boatType);
                    boat->setVariant(saved.boatType);
                    boatType = saved.boatType;
                }
            }
            if (auto* frame =
                    dynamic_cast<entity::ItemFrameEntity*>(animal.get())) {
                if (saved.frameFacing >= 0) {
                    frame->setFacing(saved.frameFacing);
                } else {
                    frame->setFacingFromAngles(saved.yaw, saved.pitch);
                }
                if (!saved.frameItem.empty()) {
                    if (const auto* def = inventory::ItemRegistry::
                            byIdentifier(saved.frameItem))
                        frame->setHeldItem(def->id,
                                           std::max(1, saved.frameItemCount),
                                           -1);
                }
                if (saved.frameRotation > 0)
                    frame->setRotation(saved.frameRotation);
            }
            animal->setDimension(dimension);
            animal->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
            if (saved.health >= 0.0f) animal->setHealth(saved.health);
            animals_.emplace(entityId, std::move(animal));
            if (saved.villager) {
                village::VillagerTradeState vs;
                vs.type = static_cast<village::VillagerType>(
                    std::clamp(saved.villagerType, 0, 6));
                vs.profession = static_cast<village::VillagerProfession>(
                    std::clamp(saved.villagerProfession, 0, 14));
                vs.level = std::clamp(saved.villagerLevel, 1,
                                      village::kVillagerMaxLevel);
                vs.experience = std::max(0, saved.villagerExperience);
                vs.offerUses = saved.villagerOfferUses;
                if (vs.offerUses.empty())
                    vs.offerUses.assign(village::offerUsesSize(
                        vs.profession, vs.level), 0);
                villagerTrades_.emplace(entityId, std::move(vs));
                const auto& state = villagerTrades_.at(entityId);
                villagerSkin = std::string(village::typeSkinName(state.type)) +
                    "/" + village::professionSkinName(state.profession) +
                    "/" + std::to_string(state.level);
            }
        }
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = entityId;
                packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
                packet->entityData = typeId;
                packet->dimension = static_cast<int>(dimension);
                packet->showBottom = showBottom;
                networkHandler_->sendPacket(packet);
                if (!villagerSkin.empty()) {
                    auto variant = std::make_shared<
                        ::network::packet::s2c::play::EntityVariantS2CPacket>();
                    variant->entityId = entityId;
                    variant->variant = villagerSkin;
                    networkHandler_->sendPacket(variant);
                }
                if (!boatType.empty()) {
                    auto variant = std::make_shared<
                        ::network::packet::s2c::play::EntityVariantS2CPacket>();
                    variant->entityId = entityId;
                    variant->variant = boatType;
                    networkHandler_->sendPacket(variant);
                }
                // Restored crystal beams (respawn sequence) — sent right
                // after the spawn packet so the client's pending-target
                // path also covers the ordering race.
                if (isCrystal && saved.crystalHasBeam) {
                    auto beam = std::make_shared<
                        ::network::packet::s2c::play::EntityBeamTargetS2CPacket>();
                    beam->entityId = entityId;
                    beam->has = true;
                    beam->x = saved.crystalBeamX;
                    beam->y = saved.crystalBeamY;
                    beam->z = saved.crystalBeamZ;
                    networkHandler_->sendPacket(beam);
                }
            }
        }
    }
}



void IntegratedServer::saveBasicData() {
    // /save-all and the autosave thread share this entry point; the
    // mutex keeps two writers from touching the save files at once.
    std::lock_guard<std::mutex> saveLock(saveBasicDataMutex_);
    if (!saveHandler_) return;
    bool success = true;
    // Persist dirty chunks for every loaded dimension — each dimension has
    // its own region directory (Java DIM-1 layout for the Nether).
    for (const auto& [world, dimension] : {
            std::pair<world::ServerWorld*, ::world::Dimension>{overworldWorld_.get(), ::world::Dimension::Overworld},
            std::pair<world::ServerWorld*, ::world::Dimension>{netherWorld_.get(), ::world::Dimension::Nether},
            std::pair<world::ServerWorld*, ::world::Dimension>{endWorld_.get(), ::world::Dimension::End}}) {
        if (!world) continue;
        const auto dirtySnapshots = world->createDirtySnapshots();
        for (const auto& dirty : dirtySnapshots) {
            if (saveHandler_->saveChunks(dirty.snapshot, 0, dimension)) {
                world->acknowledgeSavedChunks(dirty.chunkVersions);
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
        player.yaw = playerYaw_;
        player.pitch = playerPitch_;
        player.onGround = playerOnGround_;
        player.dimension = ::world::dimensionNbtId(playerDimension_);
        player.experienceProgress = experienceProgress_;
        player.experienceLevel = experienceLevel_;
        player.totalExperience = totalExperience_;
        // Java player NBT vitals + ActiveEffects persistence.
        player.health = playerVitals_.health;
        player.air = playerVitals_.air;
        player.fireTicks = playerFireTicks_;
        player.absorptionAmount = absorptionAmount_;
        // Java HungerManager + PlayerAbilities NBT persistence.
        player.foodLevel = hungerManager_.getFoodLevel();
        player.saturation = hungerManager_.getSaturationLevel();
        player.foodExhaustionLevel = hungerManager_.getExhaustion();
        player.foodTickTimer = hungerManager_.getFoodTickTimer();
        player.abilitiesInvulnerable = playerAbilities_.invulnerable;
        player.abilitiesFlying = playerAbilities_.flying;
        player.abilitiesAllowFlying = playerAbilities_.allowFlying;
        player.abilitiesCreativeMode = playerAbilities_.creativeMode;
        player.abilitiesAllowModifyWorld = playerAbilities_.allowModifyWorld;
        player.abilitiesFlySpeed = playerAbilities_.getFlySpeed();
        player.abilitiesWalkSpeed = playerAbilities_.getWalkSpeed();
        player.seenCredits = seenCredits_;
        player.activeEffects.reserve(playerEffects_.size());
        for (const auto& e : playerEffects_) {
            if (!effect::showsIcon(static_cast<effect::Id>(e.id))) continue;
            player.activeEffects.push_back(
                {static_cast<int>(e.id), e.amplifier, e.durationTicks,
                 e.maxDurationTicks});
        }
    }
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        player.selectedSlot = playerInventory_.getSelectedSlot();
        for (int slot = 0; slot < inventory::PlayerInventory::SLOT_COUNT; ++slot) {
            const inventory::ItemStack& stack = playerInventory_.getSlotByIndex(slot);
            if (stack.isEmpty()) continue;
            ::world::SavedInventoryItem item;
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
            item.potionType = stack.potionType;
            item.customPotionColor = stack.customPotionColor;
            item.customPotionEffects =
                inventory::encodeCustomPotionEffects(stack.customPotionEffects);
            item.fireworkFlight = stack.fireworkFlight;
            item.fireworkExplosions =
                inventory::encodeFireworkExplosions(stack.fireworkExplosions);
            if (const auto* def = inventory::ItemRegistry::byId(stack.item)) {
                item.identifier = def->identifier;
            }
            player.inventory.push_back(item);
        }
    }
    // /gamemode updates the handler's gameModeId but never saveGameMode_ —
    // sync it here so level.dat records the mode the player actually has
    // (Java persists GameType in level.dat).
    if (networkHandler_) {
        static const char* const kModeNames[] = {
            "survival", "creative", "adventure", "spectator"};
        const int id = networkHandler_->gameModeId();
        if (id >= 0 && id <= 3) saveGameMode_ = kModeNames[id];
    }
    // Java LevelProperties: the mutable world state level.dat carries —
    // world age/day time, weather timers and the live gamerule set.
    ::world::SavedWorldRuntimeState runtime;
    runtime.worldAge = worldAgeTicks_.load();
    runtime.dayTime = overworldTimeOfDay_.load();
    runtime.raining = weatherRaining_;
    runtime.thundering = weatherThundering_;
    if (weatherClearTick_ >= 0) {
        runtime.clearWeatherTime = static_cast<int>(std::max<std::int64_t>(
            0, weatherClearTick_ - worldAgeTicks_.load()));
        // Java tracks rain/thunder countdowns separately; our weather
        // model shares the single auto-clear timer.
        runtime.rainTime = runtime.raining ? runtime.clearWeatherTime : 0;
        runtime.thunderTime = runtime.thundering ? runtime.clearWeatherTime : 0;
    }
    runtime.difficultyLocked = difficultyLocked_.load();
    runtime.initialized = true;
    runtime.gameRules = ::server::command::GameRule::snapshotAll();
    success = saveHandler_->saveWorld(worldSeed_, saveGameMode_, saveLevelName_,
        saveSpawnX_, saveSpawnY_, saveSpawnZ_, {}, nullptr,
        difficulty_.load(), &runtime) && success;
    // Persist every live entity per dimension (Java entities/ region
    // files), alongside the chunk and player data.
    savePersistedEntities();
    if (!savePlayerUuid_.empty()) {
        success = saveHandler_->savePlayerData(savePlayerUuid_, player) && success;
        // Java PlayerManager.saveAllPlayerData -> advancement tracker save.
        {
            std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
            advancements_.save(advancementWorldDir_, advancementPlayerUuid_);
        }
    }
    if (!success) ::util::Logger::error("Server", "IntegratedServer: autosave failed");
}

} // namespace server
