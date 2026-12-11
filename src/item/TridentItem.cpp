#include "item/TridentItem.h"

#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "server/world/ServerWorld.h"
#include "block/Blocks.h"

#include <cmath>
#include <string>

namespace item {

namespace {

// Java Entity.isTouchingWater for the using player: water at feet or
// waist (same approximation EntityManager uses for AI goals).
bool touchingWater(const ItemUsageContext& context) {
    if (!context.world) return false;
    const auto wet = [&](double wy) {
        std::uint16_t id = 0;
        if (!context.world->getBlockIfLoaded(
                static_cast<int>(std::floor(context.playerX)),
                static_cast<int>(std::floor(wy)),
                static_cast<int>(std::floor(context.playerZ)), id))
            return false;
        const auto& name = block::Blocks::fromRawId(id).name;
        return name.find("water") != std::string::npos ||
               name.find("bubble_column") != std::string::npos;
    };
    return wet(context.playerY) || wet(context.playerY + 0.9);
}

} // namespace

ActionResult TridentItem::use(ItemUsageContext& context) {
    // Java TridentItem.use: a fully-damaged trident fails outright, and
    // a riptide-charged one only starts the SPEAR use action in water
    // or rain (isTouchingWaterOrRain).
    if (!context.stack || context.stack->isEmpty()) {
        return ActionResult::FAIL;
    }
    const int maxDamage = inventory::itemMaxDamage(context.stack->item);
    if (maxDamage > 0 && context.stack->damage >= maxDamage) {
        return ActionResult::FAIL;
    }
    const int riptide =
        enchantment::getLevel(*context.stack, enchantment::RIPTIDE);
    if (riptide > 0 &&
        !(touchingWater(context) || context.weatherRaining)) {
        return ActionResult::FAIL;
    }
    return ActionResult::SUCCESS;
}

} // namespace item
