#pragma once

#include "item/Item.h"

namespace item {

// Java: EndCrystalItem — right-click obsidian/bedrock to place an End
// Crystal; in The End the placement also feeds EnderDragonFight's
// respawnDragon check (four crystals on the exit portal rim).
class EndCrystalItem : public Item {
public:
    explicit EndCrystalItem(int id) : Item(id) {}

    ActionResult useOnBlock(ItemUsageContext& context) override;
};

} // namespace item
