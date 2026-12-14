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
#include "network/packet/GameStateChangeS2CPacket.h"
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

void IntegratedServer::tickPortalTravel() {
    // Java Entity.updateInPortal / baseTick portal check, run once per
    // server tick. Standing inside a lit portal starts the travel cooldown.
    if (portalCooldownTicks_ > 0) {
        --portalCooldownTicks_;
    }
    if (!serverWorld_) return;
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    const int bx = static_cast<int>(std::floor(px));
    const int by = static_cast<int>(std::floor(py));
    const int bz = static_cast<int>(std::floor(pz));
    // Check the feet and head cells like Java's entity bounding-box portal
    // test (the portal interior is 2x3, so one of these always overlaps).
    // End portals take priority if somehow both overlap.
    const bool insideEnd =
        isEndPortalBlock(serverWorld_->getBlock(bx, by, bz)) ||
        isEndPortalBlock(serverWorld_->getBlock(bx, by + 1, bz));
    const bool inside = insideEnd ||
        isNetherPortalBlock(serverWorld_->getBlock(bx, by, bz)) ||
        isNetherPortalBlock(serverWorld_->getBlock(bx, by + 1, bz));
    if (!inside) {
        portalStanding_ = false;
        portalTravelDelayTicks_ = 0;
        portalEntryDuringCooldown_ = false;
        portalTravelIsEnd_ = false;
        return;
    }
    portalTravelIsEnd_ = insideEnd;
    // Edge-triggered like a door: travel only when the player enters the
    // portal volume. Java re-travels on a timer while standing inside,
    // which ping-pongs the player between dimensions every cooldown; with
    // full world swaps that costs a whole chunk stream each time.
    if (portalStanding_) {
        // A crossing is already queued: count down, then execute. If the
        // player stepped out mid-delay the !inside branch above cancelled it.
        if (portalTravelDelayTicks_ > 0 && --portalTravelDelayTicks_ == 0) {
            const ::world::Dimension before = playerDimension_;
            travelThroughPortal();
            if (playerDimension_ == before) {
                // Travel failed (e.g. no floor for a portal frame): let the
                // player retry instead of leaving them stuck inside.
                portalStanding_ = false;
                portalCooldownTicks_ = 40;
            }
        } else if (portalTravelDelayTicks_ == 0 && portalCooldownTicks_ == 0 &&
                   portalEntryDuringCooldown_) {
            // The player walked in during the cooldown: fire the crossing
            // now that it has expired instead of requiring a re-entry.
            portalEntryDuringCooldown_ = false;
            beginPortalTravel();
        }
        return;
    }
    portalStanding_ = true;
    if (portalCooldownTicks_ > 0) {
        portalEntryDuringCooldown_ = true;
        return;
    }
    beginPortalTravel();
}



void IntegratedServer::beginPortalTravel() {
    const ::world::Dimension from = playerDimension_;
    if (portalTravelIsEnd_) {
        // End crossings have fixed anchors: the stronghold portal leads to
        // the End spawn platform; the End exit portal leads back to the
        // stored Overworld position.
        double px = 0.0, pz = 0.0;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            px = playerX_;
            pz = playerZ_;
        }
        world::ServerWorld* target = ensureWorld(
            from == ::world::Dimension::End ? ::world::Dimension::Overworld
                                            : ::world::Dimension::End);
        if (!target) return;
        world::ServerChunkManager* manager = chunkManagerFor(
            from == ::world::Dimension::End ? ::world::Dimension::Overworld
                                            : ::world::Dimension::End);
        if (!manager) return;
        const double ax = from == ::world::Dimension::End && endReturnValid_
                              ? endReturnX_ : (from == ::world::Dimension::End ? px : 100.0);
        const double az = from == ::world::Dimension::End && endReturnValid_
                              ? endReturnZ_ : (from == ::world::Dimension::End ? pz : 0.0);
        manager->requestChunksWarmup(
            static_cast<int>(std::floor(ax / 16.0)),
            static_cast<int>(std::floor(az / 16.0)), 3);
        portalTravelDelayTicks_ = 40;
        return;
    }
    const ::world::Dimension to = ::world::otherDimension(from);
    if (to == from || to == ::world::Dimension::End) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Java: the Nether is 1/8 scale, so positions divide/multiply by 8.
    const double scale = ::world::coordinateScale(to) / ::world::coordinateScale(from);
    const double tx = px * scale;
    const double tz = pz * scale;

    // Create the destination world (cheap: no chunks yet) and queue chunk
    // generation around the arrival point on its worker pool. The crossing
    // itself is deferred by portalTravelDelayTicks_ so createPortal's
    // getBlock/setBlock calls hit already-generated terrain instead of
    // synchronously generating Nether chunks on this thread.
    world::ServerWorld* targetWorld = ensureWorld(to);
    if (!targetWorld) return;
    world::ServerChunkManager* manager = chunkManagerFor(to);
    if (!manager) return;
    // Warmup-only: generate around the arrival point without streaming
    // packets to a client that is still in the other dimension. Radius 2
    // (13 chunks, circular) covers the portal frame plus a small margin —
    // Nether generation is heavy enough that a bigger warmup pegs every
    // core and freezes the client; the rest streams after the crossing.
    manager->requestChunksWarmup(
        static_cast<int>(std::floor(tx / 16.0)),
        static_cast<int>(std::floor(tz / 16.0)), 2);
    portalTravelDelayTicks_ = 40; // ~2s at 20 TPS
}



void IntegratedServer::travelThroughPortal() {
    if (portalTravelIsEnd_) {
        travelEndPortal();
        return;
    }
    const ::world::Dimension from = playerDimension_;
    const ::world::Dimension to = ::world::otherDimension(from);
    if (to == from || to == ::world::Dimension::End) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Java: the Nether is 1/8 scale, so positions divide/multiply by 8.
    const double scale = ::world::coordinateScale(to) / ::world::coordinateScale(from);
    const double tx = px * scale;
    const double tz = pz * scale;

    world::ServerWorld* targetWorld = ensureWorld(to);
    if (!targetWorld) return;

    // Java PortalForcer: reuse a portal near the destination if one exists,
    // otherwise build a new obsidian frame portal.
    std::array<int, 3> dest{};
    if (const auto found = findPortalNear(*targetWorld, tx, py, tz)) {
        dest = *found;
    } else {
        const auto created = createPortal(*targetWorld, tx, py, tz);
        if (!created) return;
        dest = *created;
    }

    // Java: reuse portals as-is. The returned destination is the
    // exact bottom interior corner/row of the validated portal plane.
    // Packet order matters: the client swaps its world snapshot on
    // DimensionChange before the teleport and the new dimension's chunk
    // stream arrive.
    double destX = 0.0, destY = 0.0, destZ = 0.0;
    float destYaw = 0.0f, destPitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = dest[0] + 0.5;
        playerY_ = dest[1] + 1.0;
        playerZ_ = dest[2] + 0.5;
        playerOnGround_ = false;
        fallDistance_ = 0.0;
        destX = playerX_;
        destY = playerY_;
        destZ = playerZ_;
        destYaw = playerYaw_;
        destPitch = playerPitch_;
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto dimensionPacket =
                std::make_shared<::network::packet::s2c::play::DimensionChangeS2CPacket>();
            dimensionPacket->dimension = ::world::dimensionName(to);
            networkHandler_->sendPacket(dimensionPacket);

            auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            packet->x = destX;
            packet->y = destY;
            packet->z = destZ;
            packet->yaw = destYaw;
            packet->pitch = destPitch;
            packet->teleportId = armTeleportConfirm();
            networkHandler_->sendPacket(packet);
        }
    }
    // Java Entity.getDefaultNetherPortalCooldown() = 300 ticks (15s).
    // portalCooldownTicks_ = 300;
    portalCooldownTicks_ = 1;
    setActiveDimension(to);
}



void IntegratedServer::travelEndPortal() {
    const ::world::Dimension from = playerDimension_;
    ::world::Dimension to;
    double dx = 0.0, dy = 0.0, dz = 0.0;
    float yaw = 0.0f, pitch = 0.0f;

    if (from == ::world::Dimension::End) {
        to = ::world::Dimension::Overworld;
        if (endReturnValid_) {
            dx = endReturnX_; dy = endReturnY_; dz = endReturnZ_;
            yaw = endReturnYaw_; pitch = endReturnPitch_;
        } else {
            // No recorded return: fall back to safe terrain near origin.
            const int sy = ::world::ChunkSerializer::surfaceYAfterCavesSolid(
                worldSeed_, 8, 8);
            dx = 8.5; dy = (sy > 0 ? sy + 1 : 64); dz = 8.5;
            yaw = 0.0f; pitch = 0.0f;
        }
    } else {
        to = ::world::Dimension::End;
        // Remember where to return (Java keeps your Overworld position).
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            endReturnX_ = playerX_; endReturnY_ = playerY_; endReturnZ_ = playerZ_;
            endReturnYaw_ = playerYaw_; endReturnPitch_ = playerPitch_;
            endReturnValid_ = true;
            yaw = playerYaw_; pitch = playerPitch_;
        }
        // Java ServerPlayerEntity.changeDimension -> THE_END: the player
        // is placed at the forced spawn point (100,50,0) minus one block
        // with yaw 90, and a 5x5 obsidian platform is stamped at y=48
        // (air cleared y49-51) on every End entry.
        dx = 100.0; dy = 49.0; dz = 0.0;
        yaw = 90.0f; pitch = 0.0f;
    }

    world::ServerWorld* targetWorld = ensureWorld(to);
    if (!targetWorld) return;
    if (to == ::world::Dimension::End) {
        ensureEndDragonFight();
        // Java changeDimension platform loop: t,u in [-2,2], v in [-1,3);
        // w = o+u, x = p+v, z = q-t -> obsidian at y=48, air at y49-51.
        const std::uint16_t obsidianId = static_cast<std::uint16_t>(block::BlockId::OBSIDIAN);
        const std::uint16_t airId = static_cast<std::uint16_t>(block::BlockId::AIR);
        std::vector<std::array<int, 3>> platformUpdates;
        for (int t = -2; t <= 2; ++t) {
            for (int u = -2; u <= 2; ++u) {
                for (int v = -1; v < 3; ++v) {
                    const int wx = 100 + u;
                    const int wy = 49 + v;
                    const int wz = 0 - t;
                    const std::uint16_t id = v < 0 ? obsidianId : airId;
                    if (targetWorld->getBlock(wx, wy, wz) == id) continue;
                    if (!targetWorld->setBlock(wx, wy, wz, id)) continue;
                    platformUpdates.push_back({wx, wy, wz});
                }
            }
        }
        for (const auto& u : platformUpdates)
            sendBlockUpdate(u[0], u[1], u[2],
                            targetWorld->getBlock(u[0], u[1], u[2]), to);
    }

    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = dx; playerY_ = dy; playerZ_ = dz;
        playerYaw_ = yaw; playerPitch_ = pitch;
        playerOnGround_ = false;
        fallDistance_ = 0.0;
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto dimensionPacket =
                std::make_shared<::network::packet::s2c::play::DimensionChangeS2CPacket>();
            dimensionPacket->dimension = ::world::dimensionName(to);
            networkHandler_->sendPacket(dimensionPacket);

            auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            packet->x = dx; packet->y = dy; packet->z = dz;
            packet->yaw = yaw; packet->pitch = pitch;
            packet->teleportId = armTeleportConfirm();
            networkHandler_->sendPacket(packet);

            // Java ServerPlayerEntity.changeDimension: END -> OVERWORLD
            // sends GAME_WON (reason 4) with 1.0 the first time (client
            // shows the credits roll) and 0.0 afterwards; seenCredits
            // persists in player NBT.
            if (from == ::world::Dimension::End &&
                to == ::world::Dimension::Overworld) {
                float wonValue = 0.0f;
                {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    wonValue = seenCredits_ ? 0.0f : 1.0f;
                    seenCredits_ = true;
                }
                auto gameWon =
                    std::make_shared<::network::packet::s2c::play::GameStateChangeS2CPacket>();
                gameWon->reason = 4;   // GameStateChangeS2CPacket.GAME_WON
                gameWon->value = wonValue;
                networkHandler_->sendPacket(gameWon);
            }
        }
    }
    portalCooldownTicks_ = 1;
    portalTravelIsEnd_ = false;
    setActiveDimension(to);
}



std::optional<std::array<int, 3>> IntegratedServer::findPortalNear(
        world::ServerWorld& world, double x, double y, double z) const {
    // Java getPortal: preload/scan POIs within 128 blocks, choose the
    // closest Nether portal POI, validate the AreaHelper, and use its
    // lower-corner teleport position.
    const auto candidates = world.portalBlocksNear(
        static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)),
        static_cast<int>(std::floor(z)), 128);

    std::optional<std::array<int, 3>> best;
    double bestDistance = std::numeric_limits<double>::max();

    for (const auto& candidate : candidates) {
        const std::uint16_t candidateId =
            world.getBlock(candidate[0], candidate[1], candidate[2]);
        const std::string stateKey = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(candidateId));

        for (const char axis : {'x', 'z'}) {
            if (stateKey != "axis=x" && stateKey != "axis=z" &&
                stateKey != "minecraft:nether_portal" && !stateKey.empty())
                continue;
            if (axis == 'x' && stateKey == "axis=z") continue;
            if (axis == 'z' && stateKey == "axis=x") continue;

            const int w0 = axis == 'x' ? candidate[0] : candidate[2];
            const int t0 = axis == 'x' ? candidate[2] : candidate[0];

            auto isPortalCell = [&](int w, int py, int t) {
                const int px = axis == 'x' ? w : t;
                const int pz = axis == 'x' ? t : w;
                return isNetherPortalBlock(world.getBlock(px, py, pz));
            };

            if (!isPortalCell(w0, candidate[1], t0)) continue;

            int wMin = w0, wMax = w0, yMin = candidate[1], yMax = candidate[1];
            constexpr int scanLimit = 21;
            while (wMin - 1 >= w0 - scanLimit &&
                   isPortalCell(wMin - 1, candidate[1], t0)) --wMin;
            while (wMax + 1 <= w0 + scanLimit &&
                   isPortalCell(wMax + 1, candidate[1], t0)) ++wMax;
            while (yMin - 1 >= candidate[1] - scanLimit &&
                   isPortalCell(w0, yMin - 1, t0)) --yMin;
            while (yMax + 1 <= candidate[1] + scanLimit &&
                   isPortalCell(w0, yMax + 1, t0)) ++yMax;

            const int width = wMax - wMin + 1;
            const int height = yMax - yMin + 1;
            if (width < 2 || width > 21 || height < 3 || height > 21)
                continue;

            bool complete = true;
            for (int w = wMin; w <= wMax && complete; ++w)
                for (int py = yMin; py <= yMax && complete; ++py)
                    if (!isPortalCell(w, py, t0)) complete = false;
            if (!complete) continue;

            // Java AreaHelper validates the four obsidian borders.
            bool framed = true;
            for (int py = yMin; py <= yMax && framed; ++py) {
                auto isObsidianAt = [&](int w, int y, int t) {
                    const int px = axis == 'x' ? w : t;
                    const int pz = axis == 'x' ? t : w;
                    return block::Blocks::fromRawId(world.getBlock(px, y, pz)).name
                           == "minecraft:obsidian";
                };
                if (!isObsidianAt(wMin - 1, py, t0) ||
                    !isObsidianAt(wMax + 1, py, t0)) framed = false;
            }
            for (int w = wMin; w <= wMax && framed; ++w) {
                const int px1 = axis == 'x' ? w : t0;
                const int pz1 = axis == 'x' ? t0 : w;
                if (block::Blocks::fromRawId(world.getBlock(px1, yMin - 1, pz1)).name
                    != "minecraft:obsidian" ||
                    block::Blocks::fromRawId(world.getBlock(px1, yMax + 1, pz1)).name
                    != "minecraft:obsidian") framed = false;
            }
            if (!framed) continue;

            const int destX = axis == 'x' ? (wMin + wMax) / 2 : t0;
            const int destZ = axis == 'x' ? t0 : (wMin + wMax) / 2;
            const double dx = destX + 0.5 - x;
            const double dy = yMin + 0.5 - y;
            const double dz = destZ + 0.5 - z;
            const double distance = dx * dx + dy * dy + dz * dz;
            if (distance < bestDistance) {
                bestDistance = distance;
                best = std::array<int, 3>{destX, yMin, destZ};
            }
        }
    }
    return best;
}


std::optional<std::array<int, 3>> IntegratedServer::createPortal(
        world::ServerWorld& world, double x, double y, double z) {
    // Java PortalForcer.createPortal: search 16 blocks in X/Z and downward
    // for a valid 3-block-high, solid-bottom candidate. Prefer the closest
    // candidate, then create a 2-wide, 3-high portal with obsidian frame.
    const std::uint16_t obsidian =
        static_cast<std::uint16_t>(block::BlockId::OBSIDIAN);
    const std::uint16_t air =
        static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::uint16_t portalId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:nether_portal", {{"axis", "x"}}));

    const int cx = static_cast<int>(std::floor(x));
    const int cz = static_cast<int>(std::floor(z));
    const int maxY = std::min(190, 254);

    int floorY = -1;
    int floorX = cx;
    int floorZ = cz;
    double bestDistance = std::numeric_limits<double>::max();

    for (int rz = cz - 16; rz <= cz + 16; ++rz) {
        for (int rx = cx - 16; rx <= cx + 16; ++rx) {
            for (int yy = maxY; yy >= 5; --yy) {
                const auto& below = block::Blocks::fromRawId(world.getBlock(rx, yy - 1, rz));
                bool clearAbove = true;
                for (int py = yy; py <= yy + 2; ++py) {
                    const auto& def = block::Blocks::fromRawId(world.getBlock(rx, py, rz));
                    if (def.solid || def.fluid) clearAbove = false;
                }
                if (!below.solid || below.fluid || !clearAbove) continue;

                // Java searches 2x3 interior space and a surrounding frame.
                // Require 2 columns and 4 supporting wall positions to be clear.
                bool candidateClear = true;
                for (int px = rx - 1; px <= rx + 1 && candidateClear; ++px)
                    for (int py = yy - 1; py <= yy + 3 && candidateClear; ++py)
                        for (int pz = rz - 1; pz <= rz + 1 && candidateClear; ++pz) {
                            if (py == yy - 1) continue;
                            const auto& def = block::Blocks::fromRawId(world.getBlock(px, py, pz));
                            if (px == rx - 1 || px == rx + 1 ||
                                py == yy + 3) {
                                continue;
                            }
                            if (def.solid || def.fluid) candidateClear = false;
                        }
                if (!candidateClear) continue;

                const double dx = rx + 0.5 - x;
                const double dy = yy + 0.5 - y;
                const double dz = rz + 0.5 - z;
                const double distance = dx * dx + dy * dy + dz * dz;
                if (distance < bestDistance) {
                    bestDistance = distance;
                    floorY = yy;
                    floorX = rx;
                    floorZ = rz;
                }
            }
        }
    }

    if (floorY < 0) {
        floorY = std::clamp(static_cast<int>(std::floor(y)), 70, 200);
        floorX = cx;
        floorZ = cz;
    }

    // Java fallback clamps and places a complete obsidian frame at the
    // bottom of a 2x3 interior. Interior left/right are one block apart.
    const int x0 = floorX - 1;
    const int x1 = floorX;
    const int y0 = floorY;
    const int y1 = floorY + 2;

    // Clear the 2x3 interior before constructing the Java-like frame.
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
            world.setBlock(px, py, floorZ, air);

    // Bottom/top rails and left/right side rails (not the interior).
    for (int px = x0 - 1; px <= x1 + 1; ++px) {
        world.setBlock(px, y0 - 1, floorZ, obsidian);
        world.setBlock(px, y1 + 1, floorZ, obsidian);
    }
    for (int py = y0 - 1; py <= y1 + 1; ++py) {
        world.setBlock(x0 - 1, py, floorZ, obsidian);
        world.setBlock(x1 + 1, py, floorZ, obsidian);
    }

    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
            world.setBlock(px, py, floorZ, portalId);

    // Java's bottom-left-ish interior is the return origin; the travel
    // packet adds 0.5 X/Z and 1.0 Y to place feet inside the portal.
    return std::array<int, 3>{(x0 + x1) / 2, y0, floorZ};
}



void IntegratedServer::ensureNetherSpawn() {
    if (netherSpawnComputed_) return;
    netherSpawnComputed_ = true;
    world::ServerWorld* nether = ensureWorld(::world::Dimension::Nether);
    if (!nether) return;
    // Java picks a safe surface column near the origin: netherrack floor
    // with two passable blocks above, lava avoided.
    const auto passable = [nether](int x, int y, int z) {
        const auto& def = block::Blocks::fromRawId(nether->getBlock(x, y, z));
        return !def.solid && !def.fluid;
    };
    const auto safeFloor = [nether, &passable](int x, int z) -> int {
        for (int y = 120; y > 8; --y) {
            const auto& floorDef = block::Blocks::fromRawId(nether->getBlock(x, y - 1, z));
            const auto& atDef = block::Blocks::fromRawId(nether->getBlock(x, y, z));
            const auto& headDef = block::Blocks::fromRawId(nether->getBlock(x, y + 1, z));
            if (!floorDef.solid || floorDef.fluid) continue;
            if (atDef.solid || atDef.fluid) continue;
            if (headDef.solid || headDef.fluid) continue;
            if (passable(x, y + 2, z)) return y;
        }
        return -1;
    };
    for (int radius = 0; radius <= 64 && netherSpawnY_ < 0; ++radius) {
        for (int dx = -radius; dx <= radius && netherSpawnY_ < 0; ++dx) {
            for (int dz = -radius; dz <= radius; ++dz) {
                if (std::max(std::abs(dx), std::abs(dz)) != radius) continue;
                const int y = safeFloor(dx, dz);
                if (y > 0) {
                    netherSpawnX_ = dx;
                    netherSpawnY_ = y;
                    netherSpawnZ_ = dz;
                    break;
                }
            }
        }
    }
    if (netherSpawnY_ < 0) {
        // Fallback: open cavern near y=64 (still inside the netherrack band).
        netherSpawnX_ = 0;
        netherSpawnY_ = 64;
        netherSpawnZ_ = 0;
    }
}



int IntegratedServer::safeSpawnColumnY(world::ServerWorld* world,
                                       int x, int z, bool requireGround) {
    if (!world) return -1;
    const int topY = 255;
    const auto defAt = [&](int y) -> const block::BlockDefinition& {
        return block::Blocks::fromRawId(world->getBlock(x, y, z));
    };
    // Highest solid, non-fluid block — Java's MOTION_BLOCKING heightmap.
    int topSolid = -1;
    for (int y = topY; y >= 0; --y) {
        const auto& def = defAt(y);
        if (def.solid && !def.fluid) { topSolid = y; break; }
    }
    if (topSolid < 0) return -1;
    // Fluid sitting on top of the ground (ocean/river/pool) — Java rejects
    // these columns via the WORLD_SURFACE vs OCEAN_FLOOR heightmap check.
    for (int y = topSolid + 1; y <= topY; ++y) {
        if (defAt(y).fluid) return -1;
    }
    const auto groundLike = [](const block::BlockDefinition& def) {
        if (def.naturalDirt || def.naturalStone) return true;
        return def.name.find("sand") != std::string::npos ||
               def.name.find("gravel") != std::string::npos ||
               def.name.find("snow") != std::string::npos;
    };
    const auto passable = [&](int y) {
        const auto& def = defAt(y);
        return !def.solid && !def.fluid;
    };
    // Walk down past buried/non-natural blocks to the standable surface,
    // like OverworldDimension.getTopSpawningBlockPosition scanning down
    // from the heightmap for the biome's top material. Bounded near the
    // top so the scan can't descend into caves.
    const int floor = std::max(1, topSolid - 8);
    for (int y = topSolid; y >= floor; --y) {
        const auto& def = defAt(y);
        if (!def.solid || def.fluid) continue;
        if (requireGround && !groundLike(def)) continue;
        if (!passable(y + 1) || !passable(y + 2)) continue;
        return y + 1;
    }
    return -1;
}



void IntegratedServer::findSafeSpawnPosition(world::ServerWorld* world,
                                             double& x, double& y, double& z) {
    if (!world) return;
    const int sx = static_cast<int>(std::floor(x));
    const int sz = static_cast<int>(std::floor(z));
    int bestX = sx, bestZ = sz, feetY = -1;
    // Java's searches (ServerWorld.init chunk spiral, bed wake-up positions)
    // expand outward from the spawn point — same here, first on natural
    // ground then on any solid surface (player-built platforms count).
    for (int pass = 0; pass < 2 && feetY < 0; ++pass) {
        const bool requireGround = pass == 0;
        const int maxRadius = requireGround ? 16 : 8;
        feetY = safeSpawnColumnY(world, sx, sz, requireGround);
        if (feetY >= 0) break;
        for (int radius = 1; radius <= maxRadius && feetY < 0; ++radius) {
            for (int dx = -radius; dx <= radius && feetY < 0; ++dx) {
                for (int dz = -radius; dz <= radius; ++dz) {
                    if (std::max(std::abs(dx), std::abs(dz)) != radius) continue;
                    const int candidate =
                        safeSpawnColumnY(world, sx + dx, sz + dz, requireGround);
                    if (candidate < 0) continue;
                    feetY = candidate;
                    bestX = sx + dx;
                    bestZ = sz + dz;
                    break;
                }
            }
        }
    }
    x = bestX + 0.5;
    z = bestZ + 0.5;
    if (feetY >= 0) y = static_cast<double>(feetY);
    // Java PlayerManager.respawnPlayer: while the player box still
    // collides and y < 255, lift one block and retry.
    for (int i = 0; i < 255 && y < 255.0; ++i) {
        if (!world->collides(Math::Box(x - 0.3, y, z - 0.3,
                                       x + 0.3, y + 1.8, z + 0.3)))
            break;
        y += 1.0;
    }
}

} // namespace server
