#pragma once

#include "item/Item.h"

namespace item {

// Java: FlintAndSteelItem — useOnBlock ignites fire on the clicked face, or
// lights an obsidian nether-portal frame when the clicked obsidian belongs
// to a valid frame (simplified NetherPortalSizer).
class FlintAndSteelItem : public Item {
public:
    explicit FlintAndSteelItem(int id) : Item(id) {}

    ActionResult useOnBlock(ItemUsageContext& context) override;

private:
    // Returns true when an obsidian portal frame was found and lit.
    bool tryIgnitePortal(ItemUsageContext& context);
    // Java CampfireBlock.method_30035: unlit campfire/soul_campfire on the
    // clicked block lights (LIT = true).
    bool lightCampfire(ItemUsageContext& context);
    bool placeFire(ItemUsageContext& context);
};

} // namespace item
