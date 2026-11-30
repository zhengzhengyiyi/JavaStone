#pragma once

#include "item/Item.h"

namespace block {
struct BlockDefinition;
}

namespace item {

// Java: MiningToolItem / PickaxeItem / AxeItem / ShovelItem / SwordItem /
// ShearsItem collapsed into one tool kind with material speed/level.
class ToolItem : public Item {
public:
    enum class Kind { PICKAXE, AXE, SHOVEL, SWORD, SHEARS };

    ToolItem(int id, Kind kind, float miningSpeed, int miningLevel);

    float getMiningSpeed(const block::BlockDefinition& block) const override;
    bool isEffectiveOn(const block::BlockDefinition& block) const override;

private:
    Kind kind_;
    float miningSpeed_;
    int miningLevel_;
};

// Java Material.canBreakByHand() approximation for the block-breaking
// progress divisor (30 for hand-breakable/effective tool, 100 otherwise).
bool blockCanBreakByHand(const block::BlockDefinition& block);

} // namespace item
