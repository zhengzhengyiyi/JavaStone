#pragma once

#include "item/Item.h"

#include <string>

namespace item {

/**
 * BoatItem — Java's net.minecraft.item.BoatItem. Right-click raycasts
 * (fluids included); on a hit the boat spawns at the exact hit position
 * with the player's yaw, then the item is consumed (creative keeps it).
 * boatType_ is the wood name ("oak" ... "dark_oak") selecting both the
 * entity texture and the dropped item.
 */
class BoatItem final : public Item {
public:
    BoatItem(int id, std::string boatType)
        : Item(id), boatType_(std::move(boatType)) {}

    ActionResult use(ItemUsageContext& context) override;

private:
    std::string boatType_;
};

} // namespace item
