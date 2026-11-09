#pragma once

#include "item/Item.h"

namespace item {

// Java: BlockItem — places its block on useOnBlock.
class BlockItem : public Item {
public:
    explicit BlockItem(int id) : Item(id) {}

    ActionResult useOnBlock(ItemUsageContext& context) override;
};

} // namespace item
