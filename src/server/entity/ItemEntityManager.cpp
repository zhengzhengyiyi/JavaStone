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
#include "network/packet/EntityVelocityS2CPacket.h"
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

void IntegratedServer::dropItemStack(
    int itemId, int count, double x, double y, double z,
    std::optional<std::array<double, 3>> initialVelocity) {
    if (!networkHandler_ || itemId <= 0 || count <= 0) return;
    const auto* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return;
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<double> jitter(-0.25, 0.25);
    std::uniform_real_distribution<double> toss(-0.05, 0.05);

    int remaining = count;
    std::shared_ptr<entity::ItemEntity> spawned;
    std::vector<entity::ItemEntity*> mergedInto;
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        if (!initialVelocity) {
            // Merge stationary loot stacks on spawn; aimed player throws
            // must get their own entity so their launch velocity is kept.
            for (auto& entry : droppedItems_) {
                if (remaining <= 0) break;
                if (entry.dimension != playerDimension_) continue;
                entity::ItemEntity& other = *entry.item;
                if (other.getItemId() != itemId || other.isEnderEye() ||
                    other.isThrownProjectile() || other.getItemAge() >= 6000 ||
                    other.getCount() >= def->maxCount) continue;
                const double dx = other.getX() - x;
                const double dy = other.getY() - y;
                const double dz = other.getZ() - z;
                if (dx * dx + dy * dy + dz * dz > 1.0) continue;
                const int moved =
                    std::min(def->maxCount - other.getCount(), remaining);
                other.setCount(other.getCount() + moved);
                remaining -= moved;
                if (std::find(mergedInto.begin(), mergedInto.end(), &other) ==
                    mergedInto.end())
                    mergedInto.push_back(&other);
            }
        }
        if (remaining > 0) {
            auto item = std::make_shared<entity::ItemEntity>(
                nextDroppedItemId_++, itemId, remaining,
                initialVelocity ? x : x + jitter(rng), y,
                initialVelocity ? z : z + jitter(rng));
            if (initialVelocity) {
                item->setVelocity((*initialVelocity)[0],
                                  (*initialVelocity)[1],
                                  (*initialVelocity)[2]);
            } else {
                item->setVelocity(toss(rng), 0.2, toss(rng));
            }
            // Java ItemEntity.spawn: fresh drops can't be picked up for
            // 10 ticks; player-thrown items use Java's 40-tick delay.
            item->setPickupDelay(initialVelocity ? 40 : 10);
            droppedItems_.push_back({item, playerDimension_});
            spawned = std::move(item);
        }
    }
    // Resend spawn packets for every stack that gained items (the client
    // dedupes by entity id and refreshes count/position) plus the new one.
    std::vector<std::shared_ptr<::network::Packet>> packets;
    auto announce = [&](const entity::ItemEntity& it) {
        auto packet = std::make_shared<
            ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
        packet->entityId = it.getId();
        packet->itemId = it.getItemId();
        packet->count = it.getCount();
        packet->x = it.getX();
        packet->y = it.getY();
        packet->z = it.getZ();
        packet->dimension = static_cast<int>(playerDimension_);
        packets.push_back(std::move(packet));
    };
    for (const entity::ItemEntity* it : mergedInto) announce(*it);
    if (spawned) announce(*spawned);
    if (packets.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    for (const auto& packet : packets) networkHandler_->sendPacket(packet);
    if (spawned && initialVelocity) {
        auto velocityPacket = std::make_shared<EntityVelocityS2CPacket>();
        velocityPacket->entityId = spawned->getId();
        velocityPacket->velocityX = (*initialVelocity)[0];
        velocityPacket->velocityY = (*initialVelocity)[1];
        velocityPacket->velocityZ = (*initialVelocity)[2];
        networkHandler_->sendPacket(velocityPacket);
    }
}



bool IntegratedServer::tryPickupDroppedItem(entity::ItemEntity& item) {
    // Java ItemEntity.playerTouch: requires pickupDelay == 0 and the player
    // bounding box intersecting the item's 0.25x0.25 box.
    if (!item.canPickup()) return false;
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Item box: 0.25 half 0.125 centered on (x, y, z). Player box: 0.6 wide,
    // 1.8 tall standing / 0.6 prone while fall-flying (Java POSE_DIMENSIONS).
    constexpr double itemHalf = 0.125;
    constexpr double playerHalf = 0.3;
    double playerHeight = 1.8;
    {
        std::lock_guard<std::mutex> stateLock(playerStateMutex_);
        if (playerFallFlying_) playerHeight = 0.6;
    }
    const bool overlap =
        std::abs(item.getX() - px) < playerHalf + itemHalf &&
        std::abs(item.getZ() - pz) < playerHalf + itemHalf &&
        item.getY() + itemHalf > py && item.getY() - itemHalf < py + playerHeight;
    if (!overlap) return false;

    std::lock_guard<std::mutex> invLock(inventoryMutex_);
    int remaining = item.getCount();
    // Merge into existing stacks first (Java ItemStack.combine-like behavior).
    for (int slot = 0; slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0; ++slot) {
        inventory::ItemStack& stack = playerInventory_.main[slot];
        if (stack.item != item.getItemId() || stack.isEmpty()) continue;
        const int room = stack.getMaxCount() - stack.count;
        if (room <= 0) continue;
        const int moved = std::min(room, remaining);
        stack.count += moved;
        remaining -= moved;
    }
    for (int slot = 0; slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0; ++slot) {
        inventory::ItemStack& stack = playerInventory_.main[slot];
        if (!stack.isEmpty()) continue;
        const int moved = std::min(stack.getMaxCount(), remaining);
        stack = inventory::ItemStack(item.getItemId(), moved);
        remaining -= moved;
    }
    if (remaining == item.getCount()) return false; // inventory full / no room
    item.setCount(remaining);
    return remaining <= 0;
}



void IntegratedServer::tickDroppedItems() {
    std::vector<int> despawnIds;
    std::vector<std::shared_ptr<::network::Packet>> itemUpdates;
    // Pearl impact positions collected under droppedItemsMutex_, applied
    // after the lock is released (teleport needs playerStateMutex_).
    std::vector<std::array<double, 3>> pearlTeleports;
    // Thrown-potion impacts: {dim, x, y, z, potionType, lingering}.
    struct PotionSplash {
        ::world::Dimension dimension;
        double x, y, z;
        std::string potionType;
        bool lingering;
        std::vector<inventory::ItemStack::CustomPotionEffect> customEffects;
    };
    std::vector<PotionSplash> potionSplashes;
    // Thrown-item (snowball/egg/experience_bottle) impacts:
    // {dim, x, y, z, kind, hitAnimalId} — hitAnimalId >= 0 means an
    // entity was struck (Java HitResult.Type.ENTITY), -1 = block hit.
    struct ThrownItemHit {
        ::world::Dimension dimension;
        double x, y, z;
        std::string kind;
        int hitAnimalId;
    };
    std::vector<ThrownItemHit> thrownItemHits;
    // Still-flying thrown items for mid-air entity-hit detection —
    // Java raycasts entities every tick; we proximity-test post-lock.
    std::vector<std::pair<std::shared_ptr<entity::ItemEntity>,
                          ::world::Dimension>> flyingThrownItems;
    bool inventoryChanged = false;
    auto queueItemUpdate = [&](entity::ItemEntity& item, ::world::Dimension dim) {
        // Resend the spawn packet so clients refresh count/position — the
        // client dedupes by entity id and updates the existing entry.
        auto packet = std::make_shared<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
        packet->entityId = item.getId();
        packet->itemId = item.getItemId();
        packet->count = item.getCount();
        packet->x = item.getX();
        packet->y = item.getY();
        packet->z = item.getZ();
        packet->dimension = static_cast<int>(dim);
        itemUpdates.push_back(std::move(packet));
    };
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
            entity::ItemEntity& item = *it->item;
            // Java: item entities only interact with players in their own
            // dimension; others keep simulating in their home world.
            world::ServerWorld* itemWorld = worldFor(it->dimension);
            const bool playerHere = it->dimension == playerDimension_;
            item.setItemAge(item.getItemAge() + 1);
            // Java: ItemEntity discards after 6000 ticks (5 minutes).
            if (item.getItemAge() > 6000) {
                despawnIds.push_back(item.getId());
                it = droppedItems_.erase(it);
                continue;
            }
            const int countBefore = item.getCount();
            if (playerHere && !item.isEnderEye() &&
                !item.isThrownProjectile() &&
                tryPickupDroppedItem(item)) {
                despawnIds.push_back(item.getId());
                it = droppedItems_.erase(it);
                inventoryChanged = true;
                continue;
            }
            if (item.getCount() != countBefore) {
                inventoryChanged = true;
                if (item.getCount() > 0) queueItemUpdate(item, it->dimension);
            }
            if (item.getCount() <= 0) {
                despawnIds.push_back(item.getId());
                it = droppedItems_.erase(it);
                continue;
            }

            // Eye of Ender: homing flight, no collision/pickup; on expiry
            // it drops as a normal item (4/5) or shatters (1/5) — Java.
            if (item.isEnderEye()) {
                const auto eyeResult = item.tickEnderEye();
                if (eyeResult == entity::ItemEntity::EyeTickResult::Shatter) {
                    despawnIds.push_back(item.getId());
                    it = droppedItems_.erase(it);
                    continue;
                }
                if (eyeResult == entity::ItemEntity::EyeTickResult::DropItem)
                    item.convertEyeToItem();
                queueItemUpdate(item, it->dimension);
                ++it;
                continue;
            }

            // Thrown ender pearl: projectile flight with block collision;
            // on impact the owner teleports (Java onCollision ->
            // requestTeleport + FALL damage 5). Applied after the lock.
            if (item.isThrownPearl()) {
                if (item.tickThrownPearl(
                        [itemWorld](const Math::Box& box) {
                            return itemWorld && itemWorld->collides(box);
                        })) {
                    pearlTeleports.push_back(
                        {item.getX(), item.getY(), item.getZ()});
                    despawnIds.push_back(item.getId());
                    it = droppedItems_.erase(it);
                    continue;
                }
                queueItemUpdate(item, it->dimension);
                ++it;
                continue;
            }

            // Thrown potion: same projectile flight as the pearl;
            // on impact the potion's effects splash in an area
            // (Java ThrownPotionEntity.onHit -> applySplashPotionDamage).
            if (item.isThrownPotion()) {
                if (item.tickThrownPearl(
                        [itemWorld](const Math::Box& box) {
                            return itemWorld && itemWorld->collides(box);
                        })) {
                    potionSplashes.push_back({it->dimension,
                        item.getX(), item.getY(), item.getZ(),
                        item.getPotionType(), item.isLingeringPotion(),
                        item.getPotionCustomEffects()});
                    despawnIds.push_back(item.getId());
                    it = droppedItems_.erase(it);
                    continue;
                }
                queueItemUpdate(item, it->dimension);
                ++it;
                continue;
            }

            // Thrown item (Java ThrownItemEntity: SnowballEntity,
            // ThrownEggEntity, ThrownExperienceBottleEntity): same
            // projectile flight as the pearl/potion. Block impact is
            // recorded here; entity hits are proximity-tested after the
            // lock (Java raycasts entities each tick).
            if (item.isThrownItem()) {
                if (item.tickThrownPearl(
                        [itemWorld](const Math::Box& box) {
                            return itemWorld && itemWorld->collides(box);
                        })) {
                    thrownItemHits.push_back({it->dimension,
                        item.getX(), item.getY(), item.getZ(),
                        item.getThrownItemKind(), -1});
                    despawnIds.push_back(item.getId());
                    it = droppedItems_.erase(it);
                    continue;
                }
                flyingThrownItems.push_back({it->item, it->dimension});
                queueItemUpdate(item, it->dimension);
                ++it;
                continue;
            }

            // Java ItemEntity.tick: gravity/drag/axis-separated collision
            // with block-slipperiness ground friction.
            item.tickWithCollision(
                [itemWorld](const Math::Box& box) {
                    return itemWorld && itemWorld->collides(box);
                },
                [itemWorld](const Math::Box& box) -> float {
                    if (!itemWorld) return 0.6f;
                    const int bx = static_cast<int>(std::floor(box.x1));
                    const int by = static_cast<int>(std::floor(box.y1)) - 1;
                    const int bz = static_cast<int>(std::floor(box.z1));
                    if (by < 0 || by >= 256) return 0.6f;
                    return block::Blocks::fromRawId(itemWorld->getBlock(bx, by, bz)).slipperiness;
                });
            // Java ItemEntity: water applies buoyancy/drag (handled in
            // tickWithCollision via inWater_); fire and lava damage the
            // item — 5 HP like Java, destroyed drops nothing.
            if (itemWorld) {
                const int bx = static_cast<int>(std::floor(item.getX()));
                const int by = static_cast<int>(std::floor(item.getY()));
                const int bz = static_cast<int>(std::floor(item.getZ()));
                const std::string& blockName = block::Blocks::fromRawId(
                    itemWorld->getBlock(bx, by, bz)).name;
                item.setInWater(blockName.find("water") != std::string::npos);
                if (blockName.find("lava") != std::string::npos ||
                    blockName == "minecraft:fire" ||
                    blockName == "minecraft:soul_fire") {
                    item.hurt(blockName.find("lava") != std::string::npos
                                  ? 0.25f : 0.1f);
                    if (item.isDead()) {
                        despawnIds.push_back(item.getId());
                        it = droppedItems_.erase(it);
                        continue;
                    }
                }
            }
            ++it;
        }

        // Java ItemEntity.tick merge pass: nearby stacks of the same item
        // combine up to maxCount (smaller into larger), on a 4-tick cadence.
        // Tick-level dedupe: a popular stack touched by many sources must
        // only emit one count-update packet per tick — the bridge applies
        // packets synchronously, so duplicates directly stall the tick.
        std::unordered_set<entity::ItemEntity*> queuedMergeUpdates;
        for (size_t i = 0; i < droppedItems_.size(); ++i) {
            auto& entryA = droppedItems_[i];
            entity::ItemEntity& a = *entryA.item;
            if (a.getCount() <= 0 || a.getItemAge() >= 6000 || a.isEnderEye() ||
                a.isThrownProjectile()) continue;
            if ((a.getItemAge() + a.getId()) % 4 != 0) continue;
            const auto* aDef = inventory::ItemRegistry::byId(a.getItemId());
            if (!aDef) continue;
            std::unordered_set<entity::ItemEntity*> mergedTargets;
            for (size_t j = i + 1; j < droppedItems_.size(); ++j) {
                auto& entryB = droppedItems_[j];
                if (entryA.dimension != entryB.dimension) continue;
                entity::ItemEntity& b = *entryB.item;
                if (b.getItemId() != a.getItemId() || b.getCount() <= 0 ||
                    b.isEnderEye() || b.isThrownProjectile()) continue;
                if (b.getItemAge() >= 6000) continue;
                if (a.getCount() >= aDef->maxCount || b.getCount() >= aDef->maxCount) continue;
                const double dx = a.getX() - b.getX();
                const double dy = a.getY() - b.getY();
                const double dz = a.getZ() - b.getZ();
                // Java expands the 0.25 box by 0.5 — centers within ~0.75.
                if (dx * dx + dy * dy + dz * dz > 0.5625) continue;
                // Larger stack absorbs the smaller one.
                entity::ItemEntity* target = a.getCount() >= b.getCount() ? &a : &b;
                entity::ItemEntity* source = target == &a ? &b : &a;
                const int room = aDef->maxCount - target->getCount();
                const int moved = std::min(room, source->getCount());
                target->setCount(target->getCount() + moved);
                source->setCount(source->getCount() - moved);
                mergedTargets.insert(target);
                mergedTargets.insert(source);
            }
            // One count-update packet per touched stack per tick, not
            // per merge — a stack absorbing many neighbours in one pass
            // must not emit a packet for every source.
            for (entity::ItemEntity* target : mergedTargets)
                if (queuedMergeUpdates.insert(target).second)
                    queueItemUpdate(*target, entryA.dimension);
        }
        // Sweep stacks emptied by merging.
        for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
            if (it->item->getCount() <= 0) {
                despawnIds.push_back(it->item->getId());
                it = droppedItems_.erase(it);
            } else {
                ++it;
            }
        }
    }
    // Java ThrownEnderpearlEntity.onCollision: requestTeleport to the
    // impact point, fallDistance = 0, then FALL damage 5 (bypasses
    // armor; feather falling still applies via PlayerDamageKind::kFall).
    for (const auto& pos : pearlTeleports) {
        float yaw = 0.0f, pitch = 0.0f;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            playerX_ = pos[0]; playerY_ = pos[1]; playerZ_ = pos[2];
            playerOnGround_ = false;
            fallDistance_ = 0.0;
            yaw = playerYaw_; pitch = playerPitch_;
            // Java FallingBlockEntity.anvil/falling-block damage:
            // FALLING_BLOCK source, exhaustion 0.1.
            damagePlayerLocked(5.0f, true, true,
                               PlayerDamageKind::kFall, false, 0.1f);
        }
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
                packet->x = pos[0]; packet->y = pos[1]; packet->z = pos[2];
                packet->yaw = yaw; packet->pitch = pitch;
                packet->teleportId = armTeleportConfirm();
                networkHandler_->sendPacket(packet);
            }
        }
        sendVitalsUpdate();
    }
    // ThrownPotionEntity impact: splash the potion's effects on the
    // player and animals in radius (applied after the item lock).
    for (const auto& splash : potionSplashes) {
        applyPotionSplash(splash.dimension, splash.x, splash.y, splash.z,
                          splash.potionType, splash.lingering,
                          splash.customEffects);
    }
    // Thrown-item mid-air entity hits (Java projectile raycast
    // approximation): proximity-test each still-flying item against
    // animals and the player, then apply the impact and despawn it.
    for (const auto& ft : flyingThrownItems) {
        entity::ItemEntity& item = *ft.first;
        const double ix = item.getX(), iy = item.getY(), iz = item.getZ();
        int hitAnimalId = -1;
        bool hitPlayer = false;
        {
            std::lock_guard<std::mutex> alock(animalsMutex_);
            for (const auto& [aid, animal] : animals_) {
                if (!animal || animal->isDead()) continue;
                if (animal->getDimension() != ft.second) continue;
                const double dx = animal->getX() - ix;
                const double dz = animal->getZ() - iz;
                const double ay = animal->getY();
                if (dx * dx + dz * dz > 0.64) continue;
                if (iy + 0.25 < ay - 0.2 || iy > ay + 1.9) continue;
                hitAnimalId = aid;
                break;
            }
        }
        if (hitAnimalId < 0 && ft.second == playerDimension_) {
            double px = 0.0, py = 0.0, pz = 0.0;
            {
                std::lock_guard<std::mutex> plock(playerStateMutex_);
                px = playerX_; py = playerY_; pz = playerZ_;
            }
            const double dx = px - ix, dz = pz - iz;
            if (dx * dx + dz * dz <= 0.64 &&
                iy + 0.25 >= py - 0.2 && iy <= py + 1.9)
                hitPlayer = true;
        }
        if (hitAnimalId < 0 && !hitPlayer) continue;
        thrownItemHits.push_back({ft.second, ix, iy, iz,
                                  item.getThrownItemKind(), hitAnimalId});
        // Despawn the projectile (Java remove() on any onCollision).
        {
            std::lock_guard<std::mutex> ilock(droppedItemsMutex_);
            for (auto it = droppedItems_.begin(); it != droppedItems_.end(); ++it) {
                if (it->item->getId() == item.getId()) {
                    despawnIds.push_back(item.getId());
                    droppedItems_.erase(it);
                    break;
                }
            }
        }
    }
    // Apply thrown-item impacts (Java onCollision):
    //  - experience_bottle: XP orbs on ANY collision.
    //  - egg: 1/8 chicken spawn on ANY collision.
    //  - snowball: damage only on ENTITY hits (3 vs blaze, else 0).
    //  - egg entity hit: damage 0 — no health loss.
    for (const auto& hit : thrownItemHits) {
        static thread_local std::mt19937 rng(std::random_device{}());
        if (hit.kind == "experience_bottle") {
            std::uniform_int_distribution<int> d5(0, 4);
            spawnExperienceOrbs(hit.x, hit.y, hit.z,
                                3 + d5(rng) + d5(rng), hit.dimension);
            continue;
        }
        if (hit.kind == "egg") {
            std::uniform_int_distribution<int> d8(0, 7);
            std::uniform_int_distribution<int> d32(0, 31);
            if (d8(rng) == 0) {
                const int chickens = d32(rng) == 0 ? 4 : 1;
                for (int c = 0; c < chickens; ++c)
                    spawnAnimalByType(hit.dimension, "minecraft:chicken",
                                      hit.x, hit.y, hit.z);
            }
        }
        if (hit.hitAnimalId < 0) continue; // block hit or player (dmg 0)
        if (hit.kind != "snowball") continue;
        std::lock_guard<std::mutex> alock(animalsMutex_);
        const auto it = animals_.find(hit.hitAnimalId);
        if (it == animals_.end() || !it->second || it->second->isDead())
            continue;
        const auto* type = it->second->getType();
        const bool isBlaze = type &&
            type->identifier == "minecraft:blaze";
        it->second->damage(isBlaze ? 3.0f : 0.0f);
    }
    if (inventoryChanged) sendInventorySync();
    if (itemUpdates.empty() && despawnIds.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    for (const auto& packet : itemUpdates) {
        networkHandler_->sendPacket(packet);
    }
    for (const int entityId : despawnIds) {
        auto despawn = std::make_shared<::network::packet::s2c::play::EntityDespawnS2CPacket>();
        despawn->entityId = entityId;
        networkHandler_->sendPacket(despawn);
    }
}

} // namespace server
