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


// ---- Advancements (Java PlayerAdvancementTracker) ----

void IntegratedServer::initPlayerAdvancements() {
    if (!networkHandler_) return;
    if (server::advancement::AdvancementManager::all().empty()) {
        // Dedicated-server / tool paths that skipped the client init
        // call — resolve the datapack with the default asset root.
        server::advancement::AdvancementManager::initialize("assets");
    }
    std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
    advancements_.load(advancementWorldDir_, advancementPlayerUuid_);
}




void IntegratedServer::fireAdvancements(
    const std::string& triggerName,
    const server::advancement::TriggerContext& ctx) {
    if (!networkHandler_) return;
    std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
    advancements_.trigger(triggerName, ctx,
        [this](int xp) { addExperience(static_cast<float>(xp)); },
        [this](const std::string& recipe) {
            triggerAdvancementRecipeUnlocked(recipe);
        });
}




void IntegratedServer::triggerAdvancementRecipeUnlocked(
    const std::string& recipeId) {
    // Java ServerRecipeBook.unlockRecipes -> RECIPE_UNLOCKED.trigger,
    // once per recipe (recipeBook.contains check).
    if (!networkHandler_ || recipeId.empty()) return;
    server::advancement::TriggerContext ctx;
    ctx.recipeId = recipeId;
    std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
    if (!unlockedAdvancementRecipes_.insert(recipeId).second) return;
    advancements_.trigger("recipe_unlocked", ctx,
        [this](int xp) { addExperience(static_cast<float>(xp)); },
        [this](const std::string& recipe) {
            triggerAdvancementRecipeUnlocked(recipe);
        });
}




server::advancement::TriggerContext IntegratedServer::advancementContext() {
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    return advancementContextLocked();
}




server::advancement::TriggerContext IntegratedServer::advancementContextLocked() {
    server::advancement::TriggerContext ctx;
    {
        ctx.x = playerX_;
        ctx.y = playerY_;
        ctx.z = playerZ_;
        ctx.dimension = ::world::dimensionName(playerDimension_);
        for (const auto& e : playerEffects_) {
            std::string_view name = effect::name(
                static_cast<effect::Id>(e.id));
            if (name.rfind("minecraft:", 0) == 0) name.remove_prefix(10);
            ctx.activeEffects.emplace_back(name);
        }
    }
    // biomeLookup_ is the Overworld climate sampler — Nether/End
    // positions would map to bogus overworld biomes (Java queries the
    // dimension's own biome source).
    if (biomeLookup_ && playerDimension_ == ::world::Dimension::Overworld) {
        const auto& biome = biomeLookup_(
            static_cast<int>(std::floor(ctx.x)),
            static_cast<int>(std::floor(ctx.z)));
        ctx.biome = biome.name;
    }
    return ctx;
}




void IntegratedServer::pollAdvancementLocation() {
    if (!networkHandler_) return;
    // Java ServerPlayerEntity.tick: LOCATION.trigger every 20 ticks.
    if (++advancementLocationTicks_ % 20 != 0) return;

    server::advancement::TriggerContext ctx = advancementContext();
    // Java LocationPredicate.feature: the structure whose bounds contain
    // the player. locateStructure finds the nearest start chunk — treat
    // starts within ~3 chunks (48 blocks) as "inside" the complex.
    ctx.featureMatch.clear();
    const auto featureFor = [&](const char* name) {
        const auto found = ::world::structure::StructureManager::locateStructure(
            name, worldSeed_, static_cast<int>(ctx.x),
            static_cast<int>(ctx.z), 3, biomeLookup_);
        if (!found) return std::string();

        // Java LocationPredicate feature checks the actual generated structure
        // bounds.  Start-chunk proximity is not structure containment; use
        // the known structure scale as a conservative guard instead of the
        // old 48-block constant for every dimension and structure type.
        const double dx = static_cast<double>(ctx.x) - found->x;
        const double dz = static_cast<double>(ctx.z) - found->z;
        const double distanceSquared = dx * dx + dz * dz;
        double containmentRadius = 48.0;
        if (std::string(name) == "end_city") containmentRadius = 64.0;
        if (std::string(name) == "fortress") containmentRadius = 96.0;
        if (std::string(name) == "bastion_remnant") containmentRadius = 96.0;
        return distanceSquared <= containmentRadius * containmentRadius
            ? found->name : std::string();
    };
    switch (playerDimension_) {
        case ::world::Dimension::Nether:
            // Java locates the structure whose bounds contain the player.
            // Keep fortress and bastion as distinct feature predicates.
            ctx.featureMatch = featureFor("fortress");
            if (ctx.featureMatch.empty())
                ctx.featureMatch = featureFor("bastion_remnant");
            break;
        case ::world::Dimension::End:
            ctx.featureMatch = featureFor("end_city");
            break;
        default:
            ctx.featureMatch = featureFor("stronghold");
            break;
    }
    fireAdvancements("location", ctx);

    // Java ServerPlayerEntity.tick: while LEVITATION is active the
    // LEVITATION trigger fires every tick with the distance travelled
    // since the effect started (field_13992/field_13973).
    bool levitating = false;
    double startX = 0.0, startY = 0.0, startZ = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        levitating = effect::find(playerEffects_, effect::Id::LEVITATION) !=
                     nullptr;
        if (levitating && !levitationTracking_) {
            levitationTracking_ = true;
            levitationStartX_ = playerX_;
            levitationStartY_ = playerY_;
            levitationStartZ_ = playerZ_;
        } else if (!levitating) {
            levitationTracking_ = false;
        }
        startX = levitationStartX_;
        startY = levitationStartY_;
        startZ = levitationStartZ_;
    }
    if (levitating && levitationTracking_) {
        const double dx = ctx.x - startX;
        const double dy = ctx.y - startY;
        const double dz = ctx.z - startZ;
        server::advancement::TriggerContext lctx = ctx;
        lctx.distanceY = dy;
        lctx.distanceHorizontal = std::sqrt(dx * dx + dz * dz);
        lctx.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        fireAdvancements("levitation", lctx);
    }
}




void IntegratedServer::tickAdvancementEnterBlock() {
    if (!networkHandler_ || !serverWorld_) return;
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    // Java Entity.updateMovement: ENTER_BLOCK.trigger fires when the
    // block at the entity's feet changes (water elytra dive, lava,
    // end gateway). Normalize state variants (water level etc.) to the
    // registry's canonical rawId — same space AdvancementManager parses.
    const std::uint16_t raw = serverWorld_->getBlock(
        static_cast<int>(std::floor(px)),
        static_cast<int>(std::floor(py)),
        static_cast<int>(std::floor(pz)));
    const auto& def = block::Blocks::fromRawId(raw);
    const auto* entry = block::Blocks::registry().get(def.name);
    const int canonical = entry ? static_cast<int>(entry->rawId) : -1;
    if (canonical == lastEnterBlockId_) return;
    lastEnterBlockId_ = canonical;
    server::advancement::TriggerContext ctx = advancementContext();
    ctx.blockId = canonical;
    ctx.blockName = def.name;
    fireAdvancements("enter_block", ctx);
}

} // namespace server
