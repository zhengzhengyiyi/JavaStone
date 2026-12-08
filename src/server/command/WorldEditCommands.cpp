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
    if (mode == 1 && oldState != airId) {
        // Java FillMode.destroy: the replaced block drops its loot.
        dropBlockLoot(oldState, x + 0.5, y + 0.5, z + 0.5);
    }
    if (!serverWorld_->setBlock(x, y, z, newState)) return false;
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

} // namespace server
