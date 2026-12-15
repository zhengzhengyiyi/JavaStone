#include "item/PotionItem.h"
#include "item/PotionBrewing.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"

namespace item {

namespace {

bool isThrowable(const inventory::ItemStack* stack) {
    if (!stack) return false;
    const auto* def = inventory::ItemRegistry::byId(stack->item);
    return def && (def->identifier == "minecraft:splash_potion" ||
                   def->identifier == "minecraft:lingering_potion");
}

} // namespace

int PotionItem::getMaxUseTime() const {
    // Java: only the drinkable potion has a use duration; splash and
    // lingering are instant throws (use() spawns the projectile).
    const auto* def = inventory::ItemRegistry::byId(getId());
    if (def && (def->identifier == "minecraft:splash_potion" ||
                def->identifier == "minecraft:lingering_potion"))
        return 0;
    return 32;
}

ActionResult PotionItem::use(ItemUsageContext& context) {
    // Java SplashPotionItem/LingeringPotionItem.use: spawn
    // ThrownPotionEntity with the stack (potion type travels in NBT),
    // decrement the stack — no drink timer (getMaxUseTime == 0).
    if (isThrowable(context.stack)) {
        if (context.throwPotion && context.throwPotion(*context.stack) &&
            !context.creative && context.stack) {
            if (context.stack->count > 1) {
                --context.stack->count;
            } else {
                context.stack->count = 0;
            }
            if (context.notifyStackChanged) context.notifyStackChanged();
        }
        return ActionResult::SUCCESS;
    }
    // Java PotionItem.use -> TypedActionResult.consume(stack): drinking
    // always succeeds regardless of effects/hunger.
    (void)context;
    return ActionResult::SUCCESS;
}

void PotionItem::finishUsing(ItemUsageContext& context) {
    if (!context.stack) return;
    const std::string potionType = context.stack->potionType;
    const int itemId = context.stack->item;
    const auto* def = inventory::ItemRegistry::byId(itemId);
    const std::string identifier = def ? def->identifier : std::string();

    // Consume one (creative keeps the stack, like Java).
    if (!context.creative) {
        if (context.stack->count > 1) {
            --context.stack->count;
        } else {
            // Java PotionItem.finishUsing: drinking a normal potion
            // leaves an empty glass bottle; splash/lingering don't.
            const auto* bottle =
                inventory::ItemRegistry::byIdentifier("minecraft:glass_bottle");
            if (identifier == "minecraft:potion" && bottle &&
                potionType != "minecraft:water" &&
                potionType != "minecraft:mundane" &&
                potionType != "minecraft:thick" &&
                potionType != "minecraft:awkward") {
                *context.stack = inventory::ItemStack(bottle->id, 1);
            } else {
                *context.stack = inventory::ItemStack();
            }
        }
    }

    // Apply the potion's status effects server-side (registry effects
    // plus any CustomPotionEffects on the stack).
    if (context.applyPotionType && !potionType.empty())
        context.applyPotionType(*context.stack);

    if (context.notifyStackChanged) context.notifyStackChanged();
}

} // namespace item
