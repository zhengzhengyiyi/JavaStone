#pragma once

#include "item/Item.h"

#include <optional>
#include <string>

namespace item {

// Java: BucketItem — filled buckets place their fluid, the empty bucket
// picks fluids back up. fluidName is "minecraft:water"/"minecraft:lava",
// or nullopt for the empty bucket.
class BucketItem : public Item {
public:
    BucketItem(int id, std::optional<std::string> fluidName)
        : Item(id), fluidName_(std::move(fluidName)) {}

    util::UseAction getUseAction() const override {
        return util::UseAction::DRINK;
    }
    ActionResult use(ItemUsageContext& context) override;

private:
    // Port of BucketItem.placeFluid: writes the fluid source into the
    // first acceptable cell at/after the hit face.
    bool placeFluid(ItemUsageContext& context, int x, int y, int z,
                    int face, int depth);
    // Replaces the held stack with the emptied/filled bucket like
    // getEmptiedStack/getFilledStack (survival only; creative keeps it).
    ActionResult consumeOrSwap(ItemUsageContext& context,
                               const char* swapToIdentifier);

    std::optional<std::string> fluidName_;
};

} // namespace item
