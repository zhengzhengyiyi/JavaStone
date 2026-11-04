#include "world/gen/feature/VillageFeatureConfig.h"
#include "util/Identifier.h"

namespace world::gen::feature {

VillageFeatureConfig::VillageFeatureConfig(const std::string& startPool, int size)
    : startPool(util::Identifier::of(startPool)), size(size) {}

VillageFeatureConfig::VillageFeatureConfig(std::shared_ptr<util::Identifier> startPool, int size)
    : startPool(startPool), size(size) {}

} // namespace world::gen::feature
