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


void IntegratedServer::explodeAt(double x, double y, double z, float power) {
    if (!serverWorld_ || !networkHandler_) return;

    // Java Explosion.collectBlocksAndDamageEntities: 16^3 ray directions
    // on the cube shell; each ray carries power h that drains 0.225 per
    // 0.3-block step plus (blastResistance + 0.3) * 0.3 for every solid
    // block it passes through. Blocks are collected while h > 0, so
    // obsidian/anvils stop the ray and shield everything behind them.
    std::unordered_set<std::uint64_t> affected;
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    // Java explosions only affect loaded chunks — its chunk cache reads
    // unloaded cells as air. getBlock() would ensureChunk -> generate
    // ~4 ms of terrain per miss on the animal thread (a creeper at the
    // world edge fired thousands of ray steps into ungenerated chunks).
    auto blockAt = [&](int bx, int by, int bz) -> std::uint16_t {
        std::uint16_t id = 0;
        serverWorld_->getBlockIfLoaded(bx, by, bz, id);
        return id;
    };
    auto isAirName = [](const std::string& n) {
        return n == "minecraft:air" || n == "minecraft:cave_air" ||
               n == "minecraft:void_air";
    };
    for (int j = 0; j < 16; ++j) {
        for (int k = 0; k < 16; ++k) {
            for (int l = 0; l < 16; ++l) {
                // Interior directions are skipped — only the cube shell.
                if (j != 0 && j != 15 && k != 0 && k != 15 &&
                    l != 0 && l != 15) continue;
                double d = static_cast<double>(j) / 15.0 * 2.0 - 1.0;
                double e = static_cast<double>(k) / 15.0 * 2.0 - 1.0;
                double f = static_cast<double>(l) / 15.0 * 2.0 - 1.0;
                const double len = std::sqrt(d * d + e * e + f * f);
                d /= len; e /= len; f /= len;
                double m = x, n = y, o = z;
                float h = power * (0.7f + unit(rng) * 0.6f);
                while (h > 0.0f) {
                    const int bx = static_cast<int>(std::floor(m));
                    const int by = static_cast<int>(std::floor(n));
                    const int bz = static_cast<int>(std::floor(o));
                    const std::uint16_t id = blockAt(bx, by, bz);
                    const auto& def = block::Blocks::fromRawId(id);
                    const bool air = isAirName(def.name);
                    if (!air || def.fluid) {
                        // Java takes max(block, fluid) blast resistance;
                        // our fluids all report 100 like Water/LavaFluid.
                        const float q = def.fluid
                            ? 100.0f
                            : block::Blocks::getBlastResistance(id);
                        h -= (q + 0.3f) * 0.3f;
                    }
                    if (h > 0.0f && !air) {
                        // 21 bits per axis, biased by 2^20 so negative
                        // coordinates pack losslessly.
                        constexpr std::int64_t kBias = 1LL << 20;
                        affected.insert(
                            ((static_cast<std::uint64_t>(
                                  static_cast<std::int64_t>(bx) + kBias)) << 42) |
                            ((static_cast<std::uint64_t>(
                                  static_cast<std::int64_t>(by) + kBias)) << 21) |
                            static_cast<std::uint64_t>(
                                static_cast<std::int64_t>(bz) + kBias));
                    }
                    m += d * 0.3;
                    n += e * 0.3;
                    o += f * 0.3;
                    h -= 0.225f;
                }
            }
        }
    }

    // Destroy the collected set. Bed halves come down in pairs like
    // Java's BedBlock.onStateReplaced.
    auto removeBedPartner = [&](int bx, int by, int bz) {
        const std::uint16_t id = blockAt(bx, by, bz);
        const std::string& name = block::Blocks::fromRawId(id).name;
        if (name.size() < 4 ||
            name.compare(name.size() - 4, 4, "_bed") != 0) return;
        const std::string key = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(id));
        std::string facing = "south", part = "foot";
        std::size_t start = 0;
        while (start <= key.size()) {
            const auto semi = key.find(';', start);
            const std::string kv = key.substr(
                start, semi == std::string::npos ? std::string::npos
                                                 : semi - start);
            const auto eq = kv.find('=');
            if (eq != std::string::npos) {
                if (kv.substr(0, eq) == "facing") facing = kv.substr(eq + 1);
                if (kv.substr(0, eq) == "part") part = kv.substr(eq + 1);
            }
            if (semi == std::string::npos) break;
            start = semi + 1;
        }
        int ox = 0, oz = 0;
        if (facing == "north") oz = -1;
        else if (facing == "south") oz = 1;
        else if (facing == "west") ox = -1;
        else ox = 1;
        const bool head = part == "head";
        const int px = bx + (head ? -ox : ox);
        const int pz = bz + (head ? -oz : oz);
        const std::uint16_t pid = blockAt(px, by, pz);
        if (block::Blocks::fromRawId(pid).name == name) {
            serverWorld_->setBlock(px, by, pz, 0);
            sendBlockUpdate(px, by, pz, 0, playerDimension_);
        }
    };
    constexpr std::int64_t kBias = 1LL << 20;
    for (const std::uint64_t key : affected) {
        const int wx = static_cast<int>(
            static_cast<std::int64_t>(key >> 42) - kBias);
        const int wy = static_cast<int>(
            static_cast<std::int64_t>((key >> 21) & 0x1FFFFF) - kBias);
        const int wz = static_cast<int>(
            static_cast<std::int64_t>(key & 0x1FFFFF) - kBias);
        const std::uint16_t id = blockAt(wx, wy, wz);
        const std::string& name = block::Blocks::fromRawId(id).name;
        if (name == "minecraft:air" || name == "minecraft:cave_air" ||
            name == "minecraft:void_air") continue;
        // Java Explosion.affectWorld: every destroyed block rolls its
        // loot table (no tool — explosions never get silk touch) before
        // being set to air.
        dropBlockLoot(id, wx + 0.5, wy + 0.5, wz + 0.5);
        serverWorld_->setBlock(wx, wy, wz, 0);
        sendBlockUpdate(wx, wy, wz, 0, playerDimension_);
        removeBedPartner(wx, wy, wz);
    }

    // Java Explosion.collectBlocksAndDamageEntities: exposure is a raycast
    // from the blast to the entity. Approximate it by sampling the segment
    // and rejecting lines that pass through a solid block.
    const double blastRadius = static_cast<double>(power) * 2.0;
    const auto explosionExposure = [&](double tx, double ty, double tz) {
        if (!serverWorld_) return 0.0;
        const double ex = tx - x;
        const double ey = ty - y;
        const double ez = tz - z;
        const double dist = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (dist < 1.0e-4) return 1.0;
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.25)));
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int bx = static_cast<int>(std::floor(x + ex * t));
            const int by = static_cast<int>(std::floor(y + ey * t));
            const int bz = static_cast<int>(std::floor(z + ez * t));
            const auto& def = block::Blocks::fromRawId(
                blockAt(bx, by, bz));
            if (def.solid && !def.fluid) return 0.0;
        }
        return 1.0;
    };

    // Java Explosion damages every entity in the power*2 box. Damage and
    // knockback use the same (1-x)*exposure falloff as LivingEntity hits.
    std::vector<::network::packet::s2c::play::EntityDamageS2CPacket> blastDamagePackets;
    std::vector<std::tuple<std::string, double, double, double, float>> blastDeadLoot;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != playerDimension_) continue;
            const Math::Box bounds = animal->getBoundingBox();
            const double ex = (bounds.x1 + bounds.x2) * 0.5;
            const double ey = (bounds.y1 + bounds.y2) * 0.5;
            const double ez = (bounds.z1 + bounds.z2) * 0.5;
            const double edx = ex - x;
            const double edy = ey - y;
            const double edz = ez - z;
            const double dist = std::sqrt(edx * edx + edy * edy + edz * edz);
            const double norm = dist / blastRadius;
            const bool animalIsDragon =
                animal->getType() &&
                animal->getType()->identifier == "minecraft:ender_dragon";
            float dealtDamage = 0.0f;
            if (animalIsDragon) {
                // Java WorldChunk.getEntities adds every EnderDragonPart
                // whose box intersects the blast query, and each part
                // takes its own damage roll: distance/exposure are
                // measured per part, the head takes the full amount and
                // every other part f/4 + min(f,1). The main entity's
                // damage() refuses explosion sources, but it still
                // receives knockback below.
                auto& brain = dragonMindFor(entityId, *animal);
                bool dragonHit = false;
                for (const auto& part : brain.partAnchors(*animal)) {
                    const double pdx = part.pos.x - x;
                    const double pdy = part.pos.y - y;
                    const double pdz = part.pos.z - z;
                    const double pdist =
                        std::sqrt(pdx * pdx + pdy * pdy + pdz * pdz);
                    const double pnorm = pdist / blastRadius;
                    if (pnorm > 1.0) continue;
                    const double pad = (1.0 - pnorm) *
                        explosionExposure(part.pos.x, part.pos.y,
                                          part.pos.z);
                    // Java has no exposure>0 gate: the formula's +1
                    // floor means even a fully blocked part takes 1.
                    const int pdamage = static_cast<int>(
                        ((pad * pad + pad) * 0.5) * 7.0 * blastRadius + 1.0);
                    if (pdamage <= 0) continue;
                    if (brain.damage(
                            *animal, static_cast<float>(pdamage),
                            server::EnderDragonBrain::DamageKind::kExplosion,
                            part.pos.x, part.pos.y, part.pos.z, dragonHooks(),
                            part.isHead
                                ? server::EnderDragonBrain::HitPart::kHead
                                : server::EnderDragonBrain::HitPart::kBody)) {
                        dragonHit = true;
                        dealtDamage += static_cast<float>(pdamage);
                    }
                }
                // Knockback uses the body centre like other entities;
                // Java applies it to the main entity even when every
                // damagePart call is refused.
                if (norm <= 1.0 && dist > 1.0e-4) {
                    const double exposure =
                        explosionExposure(ex, ey, ez);
                    const double ad = (1.0 - norm) * exposure;
                    const double inv = 1.0 / dist;
                    animal->setVelocity(
                        animal->getVelocityX() + edx * inv * ad,
                        animal->getVelocityY() + edy * inv * ad,
                        animal->getVelocityZ() + edz * inv * ad);
                }
                if (!dragonHit && norm > 1.0) continue;
            } else {
                if (norm > 1.0) continue;
                const double exposure = explosionExposure(ex, ey, ez);
                const double ad = (1.0 - norm) * exposure;
                if (ad <= 0.0) continue;
                const int damage = static_cast<int>(
                    ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
                // damageEx: explosion-sourced hits let EndCrystalEntity
                // skip its own death blast (Java !source.isExplosive()).
                if (damage <= 0 ||
                    !animal->damageEx(static_cast<float>(damage), true))
                    continue;
                dealtDamage = static_cast<float>(damage);
                const double inv = dist > 1.0e-4 ? 1.0 / dist : 0.0;
                animal->setVelocity(animal->getVelocityX() + edx * inv * ad,
                                    animal->getVelocityY() + edy * inv * ad,
                                    animal->getVelocityZ() + edz * inv * ad);
            }

            ::network::packet::s2c::play::EntityDamageS2CPacket packet;
            packet.entityId = entityId;
            packet.health = animal->getHealth();
            packet.dead = animal->isDead();
            packet.x = animal->getX();
            packet.y = animal->getY();
            packet.z = animal->getZ();
            packet.velocityX = animal->getVelocityX();
            packet.velocityY = animal->getVelocityY();
            packet.velocityZ = animal->getVelocityZ();
            packet.damage = dealtDamage;
            packet.fireTicks = animal->getBurnTicks();
            blastDamagePackets.push_back(packet);
            if (animal->isDead()) {
                if (const auto* type = animal->getType()) {
                    blastDeadLoot.emplace_back(type->identifier,
                                               animal->getX(),
                                               animal->getY() + 0.5,
                                               animal->getZ(),
                                               mobExperiencePoints(*type));
                }
            }
        }
    }
    for (const auto& packet : blastDamagePackets) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(
            std::make_shared<::network::packet::s2c::play::EntityDamageS2CPacket>(packet));
    }
    for (const auto& [name, lx, ly, lz, xp] : blastDeadLoot) {
        dropEntityLoot(name, lx, ly, lz);
        if (xp > 0.0f)
            spawnExperienceOrbs(lx, ly, lz, static_cast<int>(xp),
                                playerDimension_);
    }

    // Java Explosion also hits ItemEntitys: they aren't immune, take the
    // same damage roll against their 5 HP, are destroyed at <=0, and
    // always receive the knockback velocity — even nether_star, which is
    // only exempt from the damage itself (ItemEntity.damage).
    std::vector<int> blastDeadItemIds;
    {
        ::world::Dimension itemDim;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            itemDim = playerDimension_;
        }
        std::lock_guard<std::mutex> itemsLock(droppedItemsMutex_);
        for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
            if (it->dimension != itemDim || !it->item) { ++it; continue; }
            const double ix = it->item->getX();
            const double iy = it->item->getY();
            const double iz = it->item->getZ();
            const double edx = ix - x;
            const double edy = iy - y;
            const double edz = iz - z;
            const double dist = std::sqrt(edx * edx + edy * edy + edz * edz);
            const double norm = dist / blastRadius;
            if (norm > 1.0) { ++it; continue; }
            const double exposure = explosionExposure(ix, iy, iz);
            const double ad = (1.0 - norm) * exposure;
            if (ad <= 0.0) { ++it; continue; }
            if (dist > 1.0e-4) {
                const double inv = 1.0 / dist;
                it->item->setVelocity(
                    it->item->getVelocityX() + edx * inv * ad,
                    it->item->getVelocityY() + edy * inv * ad,
                    it->item->getVelocityZ() + edz * inv * ad);
            }
            const int damage = static_cast<int>(
                ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
            const auto* itemDef =
                inventory::ItemRegistry::byId(it->item->getItemId());
            const bool netherStar = itemDef &&
                itemDef->identifier == "minecraft:nether_star";
            if (!netherStar) {
                it->item->setHealth(it->item->getHealth() - damage);
            }
            if (it->item->getHealth() <= 0) {
                blastDeadItemIds.push_back(it->item->getId());
                it = droppedItems_.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (!blastDeadItemIds.empty()) {
        // pendingEntityDespawns_ is guarded by animalsMutex_.
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (const int id : blastDeadItemIds) {
            pendingEntityDespawns_.push_back(id);
        }
    }

    // Java Explosion damages the player with the same exposure falloff;
    // creative/spectator players are invulnerable but still get pushed.
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    const double feetDist = std::sqrt(
        (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z));
    const double feetNorm = feetDist / blastRadius;
    double velX = 0.0f, velY = 0.0f, velZ = 0.0f;
    double dbgExposure = -1.0, dbgAd = 0.0;
    if (feetNorm <= 1.0) {
        // Direction is measured to the eye position like Java's LivingEntity
        // knockback vector (entity.y + standingEyeHeight).
        const double eyeX = px;
        const double eyeY = py + 1.62;
        const double eyeZ = pz;
        const double ex = eyeX - x;
        const double ey = eyeY - y;
        const double ez = eyeZ - z;
        const double eyeDist = std::sqrt(ex * ex + ey * ey + ez * ez);
        const double exposure = explosionExposure(eyeX, eyeY, eyeZ);
        const double ad = (1.0 - feetNorm) * exposure;
        dbgExposure = exposure;
        dbgAd = ad;
        if (eyeDist > 1.0e-4 && ad > 0.0) {
            // Java ProtectionEnchantment.transformExplosionKnockback:
            // LivingEntity knockback strength drops by floor(ad*i*0.15)
            // for blast_protection level i (players always qualify).
            double kb = ad;
            {
                std::lock_guard<std::mutex> invLock(inventoryMutex_);
                const int blast = enchantment::equipmentLevel(
                    playerInventory_, enchantment::BLAST_PROTECTION);
                if (blast > 0)
                    kb -= std::floor(ad * blast * 0.15);
            }
            velX = static_cast<float>(ex / eyeDist * kb);
            velY = static_cast<float>(ey / eyeDist * kb);
            velZ = static_cast<float>(ez / eyeDist * kb);
        }
        if (saveGameMode_ != "creative" && saveGameMode_ != "spectator" && ad > 0.0) {
            const int damage = static_cast<int>(
                ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
            if (damage > 0) {
                {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    // Java DamageSources.explosion: exhaustion 0.1.
                    damagePlayerLocked(static_cast<float>(damage), true, true,
                                       PlayerDamageKind::kExplosion,
                                       false, 0.1f);
                }
                syncVitalsIfChanged();
            }
        }
    }

    auto packet = std::make_shared<::network::packet::s2c::play::ExplosionS2CPacket>();
    packet->x = static_cast<float>(x);
    packet->y = static_cast<float>(y);
    packet->z = static_cast<float>(z);
    packet->radius = power;
    packet->playerVelocityX = velX;
    packet->playerVelocityY = velY;
    packet->playerVelocityZ = velZ;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

// Java World.createExplosion(..., Explosion.DestructionType.NONE): the
// block-destruction pass is skipped entirely, but
// collectBlocksAndDamageEntities still runs — every entity in the
// power*2 box takes the same (1-d/r)*exposure damage roll and
// knockback, and the client gets the explosion packet. Used by the
// EnderDragonSpawnState exit-crystal pops (End dimension only).
void IntegratedServer::explodeNoBlocks(double x, double y, double z,
                                       float power) {
    if (!networkHandler_) return;
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    const double blastRadius = static_cast<double>(power) * 2.0;

    // Same exposure approximation as explodeAt: a sampled segment that
    // touches a solid block reads as fully blocked.
    const auto exposure = [&](double tx, double ty, double tz) -> double {
        if (!end) return 0.0;
        const double ex = tx - x, ey = ty - y, ez = tz - z;
        const double dist = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (dist < 1.0e-4) return 1.0;
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.25)));
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int bx = static_cast<int>(std::floor(x + ex * t));
            const int by = static_cast<int>(std::floor(y + ey * t));
            const int bz = static_cast<int>(std::floor(z + ez * t));
            const auto& def = block::Blocks::fromRawId(end->getBlock(bx, by, bz));
            if (def.solid && !def.fluid) return 0.0;
        }
        return 1.0;
    };

    float velX = 0.0f, velY = 0.0f, velZ = 0.0f;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::End) continue;
            const Math::Box bounds = animal->getBoundingBox();
            const double ex = (bounds.x1 + bounds.x2) * 0.5;
            const double ey = (bounds.y1 + bounds.y2) * 0.5;
            const double ez = (bounds.z1 + bounds.z2) * 0.5;
            const double edx = ex - x, edy = ey - y, edz = ez - z;
            const double dist = std::sqrt(edx * edx + edy * edy + edz * edz);
            const double norm = dist / blastRadius;
            if (norm > 1.0) continue;
            const double ad = (1.0 - norm) * exposure(ex, ey, ez);
            if (ad <= 0.0) continue;
            const int damage = static_cast<int>(
                ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
            if (damage <= 0) continue;
            if (animal->damageEx(static_cast<float>(damage), true)) {
                const double inv = dist > 1.0e-4 ? 1.0 / dist : 0.0;
                animal->setVelocity(animal->getVelocityX() + edx * inv * ad,
                                    animal->getVelocityY() + edy * inv * ad,
                                    animal->getVelocityZ() + edz * inv * ad);
            }
        }
    }

    // Player: Java LivingEntity damage + knockback away from the blast.
    {
        double px = 0.0, py = 0.0, pz = 0.0;
        bool inEnd = false;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            inEnd = playerDimension_ == ::world::Dimension::End;
            px = playerX_; py = playerY_ + 1.0; pz = playerZ_;
        }
        if (inEnd) {
            const double edx = px - x, edy = py - y, edz = pz - z;
            const double dist = std::sqrt(edx * edx + edy * edy + edz * edz);
            const double norm = dist / blastRadius;
            if (norm <= 1.0) {
                const double ad = (1.0 - norm) * exposure(px, py, pz);
                if (ad > 0.0) {
                    const int damage = static_cast<int>(
                        ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
                    if (damage > 0) {
                        float healthDamage = 0.0f;
                        {
                            std::lock_guard<std::mutex> lock(playerStateMutex_);
                            healthDamage = damagePlayerLocked(
                                static_cast<float>(damage), true, true,
                                PlayerDamageKind::kExplosion, false, 0.1f);
                        }
                        syncVitalsIfChanged();
                        if (healthDamage > 0.0f && dist > 1.0e-4) {
                            const double inv = 1.0 / dist;
                            velX = static_cast<float>(edx * inv * ad * 0.4);
                            velY = static_cast<float>(edy * inv * ad * 0.4);
                            velZ = static_cast<float>(edz * inv * ad * 0.4);
                            sendPlayerKnockback(x, z);
                        }
                    }
                }
            }
        }
    }

    auto packet = std::make_shared<::network::packet::s2c::play::ExplosionS2CPacket>();
    packet->x = static_cast<float>(x);
    packet->y = static_cast<float>(y);
    packet->z = static_cast<float>(z);
    packet->radius = power;
    packet->playerVelocityX = velX;
    packet->playerVelocityY = velY;
    packet->playerVelocityZ = velZ;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

} // namespace server
