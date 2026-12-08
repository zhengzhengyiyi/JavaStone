#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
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


void IntegratedServer::sendBlockUpdate(int x, int y, int z, std::uint16_t blockState,
                                       ::world::Dimension dimension) {
    if (!networkHandler_) return;
    auto packet = std::make_shared<::network::packet::s2c::play::BlockUpdateS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->blockState = blockState;
    packet->dimension = static_cast<int>(dimension);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}




void IntegratedServer::tickWorldTime() {
    if (!networkHandler_) return;
    // Java ServerLevelData: world age and time-of-day advance once per
    // tick; the Overworld is the only dimension with a day/night cycle.
    ++worldAgeTicks_;
    overworldTimeOfDay_ = (overworldTimeOfDay_.load() + 1) % 24000;
    sendWorldTimeUpdate();
}




void IntegratedServer::sendWorldTimeUpdate() {
    if (!networkHandler_) return;
    auto packet =
        std::make_shared<::network::packet::s2c::play::WorldTimeUpdateS2CPacket>();
    packet->time = worldAgeTicks_.load();
    packet->timeOfDay = overworldTimeOfDay_.load();
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}




void IntegratedServer::tickMobSpawners() {
    if (!::server::command::GameRule::getBool("doMobSpawning", true)) return;
    // Scan every 10 ticks; delays are counted in scan units so a
    // 20..80 delay equals Java's 200..800 tick spawnDelay.
    static int scanCounter = 0;
    if (++scanCounter % 10 != 0) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    ::world::Dimension dimension = ::world::Dimension::Overworld;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        dimension = playerDimension_;
    }
    world::ServerWorld* world = worldFor(dimension);
    if (!world) return;

    // Java MobSpawnerBaseLogic: requiredPlayerRange 16, spawnRange 4,
    // spawnCount 4, maxNearbyEntities 6, delay 200..800 ticks. Each
    // spawner's "mob" state picks the entity (Java uses block-entity
    // NBT); legacy stateless spawners fall back to the dimension mob.
    const std::string fallbackMob =
        dimension == ::world::Dimension::Nether ? "zombie_pigman"
              : dimension == ::world::Dimension::End ? "enderman"
                                                    : "silverfish";
    // All block ids named minecraft:spawner (base + mob variants).
    std::unordered_set<std::uint16_t> spawnerIds;
    for (const auto& entry : block::Blocks::registry().entries()) {
        if (entry.value.name == "minecraft:spawner")
            spawnerIds.insert(entry.rawId);
    }
    if (spawnerIds.empty()) return;
    static Random rng;
    const int dimInt = static_cast<int>(dimension);
    const int pxi = static_cast<int>(std::floor(px));
    const int pyi = static_cast<int>(std::floor(py));
    const int pzi = static_cast<int>(std::floor(pz));

    for (int dy = -16; dy <= 16; ++dy)
        for (int dz = -16; dz <= 16; ++dz)
            for (int dx = -16; dx <= 16; ++dx) {
                const int bx = pxi + dx, by = pyi + dy, bz = pzi + dz;
                // Spherical activation range like Java isPlayerInRange.
                const double ddx = bx + 0.5 - px, ddy = by + 0.5 - py,
                             ddz = bz + 0.5 - pz;
                if (ddx * ddx + ddy * ddy + ddz * ddz > 256.0) continue;
                const std::uint16_t spawnerRaw = world->getBlock(bx, by, bz);
                if (spawnerIds.count(spawnerRaw) == 0) continue;

                // Read the spawner's mob state ("mob=blaze" etc.); empty
                // for the stateless base block -> dimension fallback.
                std::string mob = fallbackMob;
                const std::string stateKey = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(spawnerRaw));
                const std::size_t mobPos = stateKey.find("mob=");
                if (mobPos != std::string::npos) {
                    mob = stateKey.substr(mobPos + 4);
                    const std::size_t semi = mob.find(';');
                    if (semi != std::string::npos) mob.resize(semi);
                }
                const int typeId = entity::EntityTypes::idForIdentifier(
                    "minecraft:" + mob);
                if (typeId < 0) continue;

                auto key = std::make_tuple(dimInt, bx, by, bz);
                auto it = spawnerDelays_.try_emplace(key, 20 + rng.nextInt(60)).first;
                int& delay = it->second;
                if (delay > 0) { --delay; continue; }

                // Activation: up to 4 spawn attempts.
                for (int i = 0; i < 4; ++i) {
                    int nearby = 0;
                    {
                        std::lock_guard<std::mutex> lock(animalsMutex_);
                        for (const auto& [id, animal] : animals_) {
                            if (!animal || animal->isDead()) continue;
                            if (animal->getTypeId() != typeId) continue;
                            if (animal->getDimension() != dimension) continue;
                            const double ex = animal->getX() - (bx + 0.5);
                            const double ey = animal->getY() - (by + 0.5);
                            const double ez = animal->getZ() - (bz + 0.5);
                            if (ex * ex + ey * ey + ez * ez < 64.0) ++nearby;
                        }
                    }
                    if (nearby >= 6) break;
                    // Flying types (Java's blaze) materialize inside the
                    // spawner cage: centered on the block, hovering just
                    // off its top face — the spawner block itself is a
                    // solid cube, so feet start at by+1.
                    const auto* typeDef = entity::EntityTypes::byId(typeId);
                    double spawnX = 0.0, spawnY = 0.0, spawnZ = 0.0;
                    if (typeDef && typeDef->flying) {
                        spawnX = bx + 0.5 + (rng.nextDouble() - 0.5) * 0.3;
                        spawnY = by + 1.0 + rng.nextDouble() * 0.3;
                        spawnZ = bz + 0.5 + (rng.nextDouble() - 0.5) * 0.3;
                        const double halfWidth = typeDef->width * 0.5;
                        if (world->collides(Math::Box(
                                spawnX - halfWidth, spawnY, spawnZ - halfWidth,
                                spawnX + halfWidth, spawnY + typeDef->height,
                                spawnZ + halfWidth)))
                            continue;
                    } else {
                        const int sx = bx + rng.nextInt(9) - 4;
                        const int sy = by + rng.nextInt(9) - 4;
                        const int sz = bz + rng.nextInt(9) - 4;
                        const auto solid = [&](int x, int y, int z) {
                            return block::Blocks::fromRawId(world->getBlock(x, y, z)).solid;
                        };
                        if (solid(sx, sy, sz) || solid(sx, sy + 1, sz)) continue;
                        if (world->getBlock(sx, sy - 1, sz) == 0) continue;
                        spawnX = sx + 0.5;
                        spawnY = sy;
                        spawnZ = sz + 0.5;
                    }
                    std::int32_t entityId = 0;
                    {
                        std::lock_guard<std::mutex> lock(animalsMutex_);
                        entityId = 2000000000;
                        while (animals_.find(entityId) != animals_.end()) ++entityId;
                        auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                            typeId, entityId, spawnX, spawnY, spawnZ);
                        animal->setDimension(dimension);
                        animals_.emplace(entityId, std::move(animal));
                    }
                    auto packet = std::make_shared<
                        ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                    packet->id = entityId;
                    packet->x = spawnX;
                    packet->y = spawnY;
                    packet->z = spawnZ;
                    packet->entityData = typeId;
                    packet->dimension = dimInt;
                    {
                        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                        if (networkHandler_) networkHandler_->sendPacket(packet);
                    }
                }
                delay = 20 + rng.nextInt(60);
            }
}




// Java AbstractFurnaceBlockEntity.serverTick: burn fuel, advance cook
// time, consume input / produce output. Runs on the 20 TPS animal-sim
// thread for every furnace in every dimension.
void IntegratedServer::initRedstoneEngine() {
    if (redstone_) return;
    server::redstone::Callbacks cb;
    cb.worldFor = [this](::world::Dimension d) { return worldFor(d); };
    cb.overworldTimeTicks = [this]() {
        return overworldTimeOfDay_.load();
    };
    cb.containerItems = [this](::world::Dimension d, int x, int y, int z)
        -> server::redstone::Callbacks::ContainerSlots {
        const int dimInt = static_cast<int>(d);
        const auto key = std::make_tuple(dimInt, x, y, z);
        {
            std::lock_guard<std::mutex> lock(chestMutex_);
            auto it = chests_.find(key);
            if (it != chests_.end())
                return {it->second.items.data(),
                        static_cast<int>(it->second.items.size())};
        }
        {
            std::lock_guard<std::mutex> lock(furnaceMutex_);
            auto it = furnaces_.find(key);
            if (it != furnaces_.end())
                return {it->second.items.data(),
                        static_cast<int>(it->second.items.size())};
        }
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        auto it = redstoneInvs_.find(key);
        if (it != redstoneInvs_.end())
            return {it->second.data(), static_cast<int>(it->second.size())};
        return {};
    };
    cb.moveContainerData = [this](::world::Dimension d,
                                  int ox, int oy, int oz,
                                  int nx, int ny, int nz) {
        const int dimInt = static_cast<int>(d);
        const auto ok = std::make_tuple(dimInt, ox, oy, oz);
        const auto nk = std::make_tuple(dimInt, nx, ny, nz);
        {
            std::lock_guard<std::mutex> lock(chestMutex_);
            auto it = chests_.find(ok);
            if (it != chests_.end()) {
                chests_[nk] = std::move(it->second);
                chests_.erase(it);
            }
        }
        {
            std::lock_guard<std::mutex> lock(furnaceMutex_);
            auto it = furnaces_.find(ok);
            if (it != furnaces_.end()) {
                furnaces_[nk] = std::move(it->second);
                furnaces_.erase(it);
            }
        }
        {
            std::lock_guard<std::mutex> lock(redstoneInvMutex_);
            auto it = redstoneInvs_.find(ok);
            if (it != redstoneInvs_.end()) {
                redstoneInvs_[nk] = std::move(it->second);
                redstoneInvs_.erase(it);
            }
        }
    };
    cb.spawnItemDrop = [this](::world::Dimension d, double x, double y,
                              double z, const inventory::ItemStack& stack,
                              double vx, double vy, double vz) {
        if (stack.isEmpty() || stack.item <= 0) return;
        auto item = std::make_shared<entity::ItemEntity>(
            nextDroppedItemId_++, stack.item, stack.count, x, y, z);
        item->setVelocity(vx, vy, vz);
        item->setPickupDelay(10);
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            droppedItems_.push_back({item, d});
        }
        if (!networkHandler_) return;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
        packet->entityId = item->getId();
        packet->itemId = stack.item;
        packet->count = stack.count;
        packet->x = item->getX();
        packet->y = item->getY();
        packet->z = item->getZ();
        packet->dimension = static_cast<int>(d);
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    };
    cb.takeDroppedItem = [this](::world::Dimension d,
                                double x0, double y0, double z0,
                                double x1, double y1, double z1)
        -> inventory::ItemStack {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        for (auto it = droppedItems_.begin(); it != droppedItems_.end(); ++it) {
            if (it->dimension != d || !it->item) continue;
            const double ex = it->item->getX(), ey = it->item->getY(),
                         ez = it->item->getZ();
            if (ex < x0 || ex > x1 || ey < y0 || ey > y1 ||
                ez < z0 || ez > z1) continue;
            const int id = it->item->getId();
            const int count = it->item->getCount();
            const int itemId = it->item->getItemId();
            pendingEntityDespawns_.push_back(id);
            droppedItems_.erase(it);
            return inventory::ItemStack(itemId, count);
        }
        return {};
    };
    cb.entitiesInBox = [this](::world::Dimension d,
                              double x0, double y0, double z0,
                              double x1, double y1, double z1)
        -> std::vector<std::array<double,3>> {
        std::vector<std::array<double,3>> out;
        auto inBox = [&](double x, double y, double z) {
            return x >= x0 && x <= x1 && y >= y0 && y <= y1 &&
                   z >= z0 && z <= z1;
        };
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            if (playerDimension_ == d &&
                inBox(playerX_, playerY_, playerZ_))
                out.push_back({playerX_, playerY_, playerZ_});
        }
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& [id, animal] : animals_) {
                if (!animal || animal->isDead() ||
                    animal->getDimension() != d) continue;
                if (inBox(animal->getX(), animal->getY(), animal->getZ()))
                    out.push_back({animal->getX(), animal->getY(),
                                   animal->getZ()});
            }
        }
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (const auto& e : droppedItems_) {
                if (e.dimension != d || !e.item) continue;
                if (inBox(e.item->getX(), e.item->getY(), e.item->getZ()))
                    out.push_back({e.item->getX(), e.item->getY(),
                                   e.item->getZ()});
            }
        }
        return out;
    };
    cb.breakBlockWithLoot = [this](::world::Dimension d, int x, int y, int z) {
        world::ServerWorld* w = worldFor(d);
        if (!w) return;
        const std::uint16_t id = w->getBlock(x, y, z);
        if (id == 0) return;
        dropBlockLoot(id, x + 0.5, y + 0.5, z + 0.5);
        w->setBlock(x, y, z, 0);
    };
    cb.igniteFire = [this](::world::Dimension d, int x, int y, int z) {
        world::ServerWorld* w = worldFor(d);
        if (!w) return;
        const std::uint16_t cur = w->getBlock(x, y, z);
        if (cur != 0) return;
        const auto& below = block::Blocks::fromRawId(w->getBlock(x, y - 1, z));
        if (below.fluid || below.solid == false) {
            // Java FireBlock.canPlaceAt: needs a solid-ish support.
        }
        w->setBlock(x, y, z,
                    static_cast<std::uint16_t>(block::Blocks::getId("minecraft:fire")));
    };
    cb.spawnAnimal = [this](::world::Dimension d, const std::string& id,
                            double x, double y, double z) {
        spawnAnimalByType(d, id, x, y, z);
    };
    cb.explodeAt = [this](::world::Dimension d, double x, double y, double z,
                          float power) {
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            if (playerDimension_ != d) return;
        }
        explodeAt(x, y, z, power);
    };
    redstone_ = std::make_unique<server::redstone::RedstoneEngine>(
        std::move(cb));
}




void IntegratedServer::tickFurnaces() {
    std::vector<std::tuple<int, int, int, int>> keys;
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        keys.reserve(furnaces_.size());
        for (const auto& [key, data] : furnaces_) keys.push_back(key);
    }
    static const ::world::RecipeManager::CookType cookTypes[3] = {
        ::world::RecipeManager::CookType::Smelting,
        ::world::RecipeManager::CookType::Blasting,
        ::world::RecipeManager::CookType::Smoking,
    };
    for (const auto& key : keys) {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        auto it = furnaces_.find(key);
        if (it == furnaces_.end()) continue;
        FurnaceData& data = it->second;
        auto& in = data.items[0];
        auto& fuel = data.items[1];
        auto& out = data.items[2];
        bool slotsChanged[3] = {false, false, false};

        const bool lit = data.litTimeRemaining > 0;
        if (lit) --data.litTimeRemaining;

        ::world::RecipeManager::CookingMatch cook;
        const bool hasInput = !in.isEmpty();
        if (hasInput && data.type >= 0 && data.type <= 2)
            cook = ::world::RecipeManager::matchCooking(in.item, cookTypes[data.type]);
        const bool outputFits = cook.valid &&
            (out.isEmpty() ||
             (out.item == cook.result.item &&
              out.count + cook.result.count <= out.getMaxCount()));
        const bool canSmelt = hasInput && cook.valid && outputFits &&
                              in.count > 0;
        const int fuelTicks = fuel.isEmpty() ? 0 : inventory::fuelBurnTimeTicks(fuel.item);

        if (data.litTimeRemaining > 0 || (canSmelt && fuelTicks > 0)) {
            if (canSmelt && data.litTimeRemaining <= 0 && fuelTicks > 0) {
                // Ignite: one fuel item buys fuelTicks of burn time.
                data.litTotalTime = fuelTicks;
                data.litTimeRemaining = fuelTicks;
                if (fuel.count > 1) --fuel.count;
                else fuel = inventory::ItemStack{};
                slotsChanged[1] = true;
            }
            if (data.litTimeRemaining > 0 && canSmelt) {
                ++data.cookTime;
                data.cookTimeTotal = cook.cookTime > 0 ? cook.cookTime : 200;
                if (data.cookTime >= data.cookTimeTotal) {
                    data.cookTime = 0;
                    if (in.count > 1) --in.count;
                    else in = inventory::ItemStack{};
                    if (out.isEmpty()) out = cook.result;
                    else out.count += cook.result.count;
                    // Java: each smelted item banks its recipe XP.
                    data.storedExperience += cook.experience;
                    slotsChanged[0] = slotsChanged[2] = true;
                }
            } else if (data.litTimeRemaining <= 0 && data.cookTime > 0) {
                data.cookTime = std::max(0, data.cookTime - 2);
            }
        } else if (data.cookTime > 0) {
            data.cookTime = std::max(0, data.cookTime - 2);
        }

        // Push progress + slot diffs to the client while this furnace's
        // GUI is open (private sync id 1).
        const bool isOpen = openFurnaceKey_ && *openFurnaceKey_ == key;
        if (!isOpen || !networkHandler_) continue;
        const int props[4] = {data.litTimeRemaining, data.litTotalTime,
                              data.cookTime, data.cookTimeTotal};
        for (int p = 0; p < 4; ++p) {
            if (data.syncedValid && data.syncedProps_[p] == props[p]) continue;
            data.syncedProps_[p] = props[p];
            auto packet = std::make_shared<
                ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
            packet->syncId = 1;
            packet->propertyId = p;
            packet->value = props[p];
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(packet);
            }
        }
        data.syncedValid = true;
        for (int s = 0; s < 3; ++s) {
            const auto& cur = data.items[s];
            const auto& prev = data.syncedItems[s];
            const bool same = cur.item == prev.item && cur.count == prev.count &&
                              cur.damage == prev.damage;
            if (same && !slotsChanged[s]) continue;
            data.syncedItems[s] = cur;
            auto packet = std::make_shared<
                ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            packet->syncId = 1;
            packet->slot = s;
            packet->stack = cur;
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(packet);
            }
        }
    }
}




void IntegratedServer::tickBrewingStands() {
    std::vector<std::tuple<int, int, int, int>> keys;
    {
        std::lock_guard<std::mutex> lock(brewingMutex_);
        keys.reserve(brewingStands_.size());
        for (const auto& [key, data] : brewingStands_) keys.push_back(key);
    }
    for (const auto& key : keys) {
        std::lock_guard<std::mutex> lock(brewingMutex_);
        auto it = brewingStands_.find(key);
        if (it == brewingStands_.end()) continue;
        BrewingStandData& data = it->second;
        auto& ingredient = data.items[0];
        auto& fuelSlot = data.items[4];
        bool slotsChanged[5] = {false, false, false, false, false};

        // Java: blaze powder fuels the stand — each powder = 20 brews.
        const bool hasFuel = data.fuel > 0;
        if (!hasFuel && !fuelSlot.isEmpty()) {
            const auto* fdef = inventory::ItemRegistry::byId(fuelSlot.item);
            if (fdef && fdef->identifier == "minecraft:blaze_powder") {
                data.fuel = 20;
                if (fuelSlot.count > 1) --fuelSlot.count;
                else fuelSlot = inventory::ItemStack{};
                slotsChanged[4] = true;
            }
        }

        // Find the first potion slot with a valid recipe.
        int brewSlot = -1;
        std::optional<inventory::ItemStack> result;
        if (!ingredient.isEmpty() && data.fuel > 0) {
            for (int s = 1; s <= 3; ++s) {
                if (data.items[s].isEmpty()) continue;
                auto r = item::brewResult(data.items[s], ingredient);
                if (r) { brewSlot = s; result = std::move(r); break; }
            }
        }

        if (brewSlot >= 0 && result) {
            ++data.brewTime;
            if (data.brewTime >= 400) {
                data.brewTime = 0;
                --data.fuel;
                // Consume one ingredient; output replaces the potion.
                if (ingredient.count > 1) --ingredient.count;
                else ingredient = inventory::ItemStack{};
                data.items[static_cast<std::size_t>(brewSlot)] = *result;
                slotsChanged[0] = slotsChanged[static_cast<std::size_t>(brewSlot)] = true;
            }
        } else {
            // Java: brew progress decays when the recipe is interrupted.
            if (data.brewTime > 0) data.brewTime = std::max(0, data.brewTime - 2);
        }

        // Push diffs to the client while this stand's GUI is open.
        const bool isOpen = openBrewingKey_ && *openBrewingKey_ == key;
        if (!isOpen || !networkHandler_) continue;
        if (data.syncedValid &&
            (data.syncedBrewTime != data.brewTime ||
             data.syncedFuel != data.fuel)) {
            data.syncedBrewTime = data.brewTime;
            data.syncedFuel = data.fuel;
            for (int p = 0; p < 2; ++p) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
                packet->syncId = 1;
                packet->propertyId = p;
                packet->value = p == 0 ? data.brewTime : data.fuel;
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(packet);
            }
        }
        data.syncedValid = true;
        for (int s = 0; s < 5; ++s) {
            const auto& cur = data.items[s];
            const auto& prev = data.syncedItems[s];
            const bool same = cur.item == prev.item && cur.count == prev.count &&
                              cur.damage == prev.damage &&
                              cur.potionType == prev.potionType;
            if (same && !slotsChanged[s]) continue;
            data.syncedItems[s] = cur;
            auto packet = std::make_shared<
                ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            packet->syncId = 1;
            packet->slot = s;
            packet->stack = cur;
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            networkHandler_->sendPacket(packet);
        }
    }
}




// ---- Pressure plates ---------------------------------------------------

void IntegratedServer::tickPressurePlates() {
    static int counter = 0;
    if (++counter % 10 != 0) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    ::world::Dimension dimension = ::world::Dimension::Overworld;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        dimension = playerDimension_;
    }
    world::ServerWorld* world = worldFor(dimension);
    if (!world) return;

    // Entities standing near the player that can press plates.
    struct StandingEntity { double x, y, z; };
    std::vector<StandingEntity> entities;
    entities.push_back({px, py, pz});
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != dimension) continue;
            const double dx = animal->getX() - px;
            const double dz = animal->getZ() - pz;
            if (dx * dx + dz * dz > 144.0) continue;
            entities.push_back({animal->getX(), animal->getY(), animal->getZ()});
        }
    }

    const auto endsWith = [](const std::string& name, const char* suffix) {
        const std::size_t n = std::strlen(suffix);
        return name.size() >= n && name.compare(name.size() - n, n, suffix) == 0;
    };
    const int centerX = static_cast<int>(std::floor(px));
    const int centerY = static_cast<int>(std::floor(py));
    const int centerZ = static_cast<int>(std::floor(pz));

    for (int dy = -3; dy <= 3; ++dy)
        for (int dz = -8; dz <= 8; ++dz)
            for (int dx = -8; dx <= 8; ++dx) {
                const int bx = centerX + dx, by = centerY + dy,
                          bz = centerZ + dz;
                const std::uint16_t raw = world->getBlock(bx, by, bz);
                if (raw == 0) continue;
                const auto& def = block::Blocks::fromRawId(raw);
                if (!endsWith(def.name, "_pressure_plate")) continue;

                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(raw));
                const bool powered = key.find("powered=true") != std::string::npos;
                bool occupied = false;
                for (const auto& e : entities) {
                    // Plate sensitivity box: the block's footprint shrunk
                    // slightly, ~0.25 tall (Java's plate AABB).
                    if (std::abs(e.x - (bx + 0.5)) > 0.75 ||
                        std::abs(e.z - (bz + 0.5)) > 0.75) continue;
                    if (e.y < static_cast<double>(by) - 0.2 ||
                        e.y > static_cast<double>(by) + 0.75) continue;
                    occupied = true;
                    break;
                }
                if (occupied == powered) continue;

                std::unordered_map<std::string, std::string> props;
                std::size_t start = 0;
                while (start <= key.size()) {
                    const std::size_t sep = key.find(';', start);
                    const std::string kv = key.substr(
                        start, sep == std::string::npos ? std::string::npos
                                                        : sep - start);
                    const std::size_t eq = kv.find('=');
                    if (eq != std::string::npos)
                        props[kv.substr(0, eq)] = kv.substr(eq + 1);
                    if (sep == std::string::npos) break;
                    start = sep + 1;
                }
                props["powered"] = occupied ? "true" : "false";
                const std::uint16_t next = static_cast<std::uint16_t>(
                    block::Blocks::stateId(def.name, props));
                if (!world->setBlock(bx, by, bz, next)) continue;
                sendBlockUpdate(bx, by, bz, next, dimension);

                // Java: a powered plate opens adjacent doors/trapdoors/
                // fence gates; stepping off closes them again.
                static const int kDirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (const auto& d : kDirs) {
                    const int nx = bx + d[0], ny = by, nz = bz + d[1];
                    const std::uint16_t nraw = world->getBlock(nx, ny, nz);
                    if (nraw == 0) continue;
                    const auto& ndef = block::Blocks::fromRawId(nraw);
                    const std::string& nn = ndef.name;
                    const bool doorLike =
                        (nn.size() >= 5 && nn.compare(nn.size()-5,5,"_door")==0) ||
                        (nn.size() >= 9 && nn.compare(nn.size()-9,9,"_trapdoor")==0) ||
                        (nn.size() >= 11 && nn.compare(nn.size()-11,11,"_fence_gate")==0);
                    if (!doorLike) continue;
                    const std::string nkey = block::Blocks::stateKeyOf(
                        static_cast<block::BlockId>(nraw));
                    if (nkey.find("open=") == std::string::npos) continue;
                    std::unordered_map<std::string, std::string> nprops;
                    std::size_t ns = 0;
                    while (ns <= nkey.size()) {
                        const std::size_t sep = nkey.find(';', ns);
                        const std::string kv = nkey.substr(
                            ns, sep == std::string::npos ? std::string::npos
                                                         : sep - ns);
                        const std::size_t eq = kv.find('=');
                        if (eq != std::string::npos)
                            nprops[kv.substr(0, eq)] = kv.substr(eq + 1);
                        if (sep == std::string::npos) break;
                        ns = sep + 1;
                    }
                    nprops["open"] = occupied ? "true" : "false";
                    nprops["powered"] = occupied ? "true" : "false";
                    const std::uint16_t nnext = static_cast<std::uint16_t>(
                        block::Blocks::stateId(nn, nprops));
                    if (!world->setBlock(nx, ny, nz, nnext)) continue;
                    sendBlockUpdate(nx, ny, nz, nnext, dimension);
                    // Doors: flip the other half to match.
                    if (nn.size() >= 5 &&
                        nn.compare(nn.size() - 5, 5, "_door") == 0) {
                        const int otherY =
                            ny + (nkey.find("half=upper") != std::string::npos
                                      ? -1 : 1);
                        const std::uint16_t otherRaw =
                            world->getBlock(nx, otherY, nz);
                        if (block::Blocks::fromRawId(otherRaw).name == nn) {
                            const std::string okey = block::Blocks::stateKeyOf(
                                static_cast<block::BlockId>(otherRaw));
                            std::unordered_map<std::string, std::string> oprops;
                            std::size_t os = 0;
                            while (os <= okey.size()) {
                                const std::size_t sep = okey.find(';', os);
                                const std::string kv = okey.substr(
                                    os, sep == std::string::npos
                                              ? std::string::npos : sep - os);
                                const std::size_t eq = kv.find('=');
                                if (eq != std::string::npos)
                                    oprops[kv.substr(0, eq)] = kv.substr(eq + 1);
                                if (sep == std::string::npos) break;
                                os = sep + 1;
                            }
                            oprops["open"] = occupied ? "true" : "false";
                            oprops["powered"] = occupied ? "true" : "false";
                            const std::uint16_t onext =
                                static_cast<std::uint16_t>(
                                    block::Blocks::stateId(nn, oprops));
                            if (world->setBlock(nx, otherY, nz, onext))
                                sendBlockUpdate(nx, otherY, nz, onext, dimension);
                        }
                    }
                }
            }
}

} // namespace server
