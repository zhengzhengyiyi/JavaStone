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



bool IntegratedServer::setBlockForCommand(int x, int y, int z,
                                          const std::string& spec, int mode) {
    if (!serverWorld_) return false;
    bool ok = false;
    const std::uint16_t newState = commandBlockState(spec, ok);
    if (!ok) return false;

    std::uint16_t oldState = 0;
    if (!serverWorld_->getBlockIfLoaded(x, y, z, oldState)) return false;
    const std::uint16_t airId =
        static_cast<std::uint16_t>(block::BlockId::AIR);
    if (mode == 2 && oldState != airId) return false; // keep: air cells only
    if (oldState == newState) return true;

    ::world::Dimension dim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dim = playerDimension_;
    }
    // Debug worlds reject the write — loot only drops for blocks that
    // were actually replaced (Java FillMode.destroy runs afterBreak
    // only on a successful removeBlock).
    if (!serverWorld_->setBlock(x, y, z, newState)) return false;
    if (mode == 1 && oldState != airId) {
        // Java FillMode.destroy: the replaced block drops its loot.
        dropBlockLoot(oldState, x + 0.5, y + 0.5, z + 0.5);
    }
    sendBlockUpdate(x, y, z, newState, dim);
    return true;
}



int IntegratedServer::fillBlocksForCommand(int x1, int y1, int z1,
                                            int x2, int y2, int z2,
                                            const std::string& spec, int mode) {
    if (!serverWorld_) return -1;
    bool ok = false;
    const std::uint16_t newState = commandBlockState(spec, ok);
    if (!ok) return -1;

    const int minX = std::min(x1, x2), maxX = std::max(x1, x2);
    const int minY = std::min(y1, y2), maxY = std::max(y1, y2);
    const int minZ = std::min(z1, z2), maxZ = std::max(z1, z2);
    const std::int64_t volume =
        static_cast<std::int64_t>(maxX - minX + 1) * (maxY - minY + 1) *
        (maxZ - minZ + 1);
    if (volume <= 0 || volume > 32768) return -1; // Java's fill limit

    ::world::Dimension dim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dim = playerDimension_;
    }
    const std::uint16_t airId =
        static_cast<std::uint16_t>(block::BlockId::AIR);

    int changed = 0;
    std::vector<std::array<int, 3>> updates;
    updates.reserve(static_cast<size_t>(volume));
    for (int x = minX; x <= maxX; ++x) {
        for (int y = minY; y <= maxY; ++y) {
            for (int z = minZ; z <= maxZ; ++z) {
                std::uint16_t oldState = 0;
                if (!serverWorld_->getBlockIfLoaded(x, y, z, oldState)) continue;
                if (mode == 2 && oldState != airId) continue; // keep
                if (oldState == newState) continue;
                if (mode == 1 && oldState != airId) {
                    dropBlockLoot(oldState, x + 0.5, y + 0.5, z + 0.5);
                }
                if (!serverWorld_->setBlock(x, y, z, newState)) continue;
                updates.push_back({x, y, z});
                ++changed;
            }
        }
    }
    for (const auto& u : updates) {
        sendBlockUpdate(u[0], u[1], u[2], newState, dim);
    }
    return changed;
}



server::command::CommandResult IntegratedServer::cloneBlocksForCommand(
    int x1, int y1, int z1, int x2, int y2, int z2,
    int destX, int destY, int destZ,
    int filterMode, const std::string& filterSpec, int overlapMode) {
    if (!serverWorld_) return {false, "Clone requires a world."};

    const int minX = std::min(x1, x2), maxX = std::max(x1, x2);
    const int minY = std::min(y1, y2), maxY = std::max(y1, y2);
    const int minZ = std::min(z1, z2), maxZ = std::max(z1, z2);
    const int sizeX = maxX - minX, sizeY = maxY - minY, sizeZ = maxZ - minZ;
    // Java: `destination` is the min corner of the destination box, which
    // spans destination..destination+dimensions.
    const int dstMinX = destX, dstMinY = destY, dstMinZ = destZ;
    const int dstMaxX = destX + sizeX, dstMaxY = destY + sizeY,
              dstMaxZ = destZ + sizeZ;

    // Java CloneCommand.Mode: NORMAL rejects overlap, FORCE/MOVE allow it.
    if (overlapMode == 0 &&
        dstMinX <= maxX && dstMaxX >= minX &&
        dstMinY <= maxY && dstMaxY >= minY &&
        dstMinZ <= maxZ && dstMaxZ >= minZ) {
        return {false, "Cannot clone: the source and destination regions overlap"};
    }
    const std::int64_t volume =
        static_cast<std::int64_t>(sizeX + 1) * (sizeY + 1) * (sizeZ + 1);
    if (volume <= 0 || volume > 32768) {
        return {false, "Cannot clone: region too large (max 32768 blocks)"};
    }

    const std::uint16_t airId =
        static_cast<std::uint16_t>(block::BlockId::AIR);
    std::uint16_t filterState = 0;
    if (filterMode == 2) {
        bool ok = false;
        filterState = commandBlockState(filterSpec, ok);
        if (!ok) return {false, "Invalid filter block: " + filterSpec};
    }

    ::world::Dimension dim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dim = playerDimension_;
    }

    // Java requires both regions fully loaded (getLoadedBlockPos /
    // isRegionLoaded). Snapshot every source block first so overlapping
    // clones read pre-write state.
    struct CloneEntry {
        int sx, sy, sz;
        int dx, dy, dz;
        std::uint16_t state;
    };
    std::vector<CloneEntry> entries;
    entries.reserve(static_cast<std::size_t>(volume));
    {
        std::uint16_t state = 0;
        for (int x = minX; x <= maxX; ++x) {
            for (int y = minY; y <= maxY; ++y) {
                for (int z = minZ; z <= maxZ; ++z) {
                    if (!serverWorld_->getBlockIfLoaded(x, y, z, state)) {
                        return {false, "Cannot clone: source area is not loaded"};
                    }
                    const bool copy = filterMode == 0 ? true
                        : filterMode == 1 ? state != airId
                        : state == filterState;
                    if (!copy) continue;
                    entries.push_back({x, y, z,
                                       x + (dstMinX - minX),
                                       y + (dstMinY - minY),
                                       z + (dstMinZ - minZ), state});
                }
            }
        }
    }
    {
        std::uint16_t tmp = 0;
        for (int x = dstMinX; x <= dstMaxX; ++x) {
            for (int y = dstMinY; y <= dstMaxY; ++y) {
                for (int z = dstMinZ; z <= dstMaxZ; ++z) {
                    if (!serverWorld_->getBlockIfLoaded(x, y, z, tmp)) {
                        return {false, "Cannot clone: destination area is not loaded"};
                    }
                }
            }
        }
    }

    struct BlockUpdate { int x, y, z; std::uint16_t state; };
    std::vector<BlockUpdate> updates;
    if (overlapMode == 2) {
        // Java Mode.MOVE clears the copied source positions to air before
        // writing (barrier two-phase suppresses neighbor updates — we
        // write air directly; block updates may fire mid-clear).
        for (const auto& e : entries) {
            if (serverWorld_->setBlock(e.sx, e.sy, e.sz, airId)) {
                updates.push_back({e.sx, e.sy, e.sz, airId});
            }
        }
    }

    int changed = 0;
    for (const auto& e : entries) {
        if (!serverWorld_->setBlock(e.dx, e.dy, e.dz, e.state)) continue;
        updates.push_back({e.dx, e.dy, e.dz, e.state});
        ++changed;
    }
    for (const auto& u : updates) {
        sendBlockUpdate(u.x, u.y, u.z, u.state, dim);
    }
    return {changed > 0,
            changed > 0 ? "Successfully cloned " + std::to_string(changed) +
                              " block(s)"
                        : "Clone failed"};
}

} // namespace server
