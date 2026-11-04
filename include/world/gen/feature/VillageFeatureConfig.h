#pragma once

#include "util/Identifier.h"
#include <memory>

namespace world::gen::feature {

class VillageFeatureConfig {
public:
    std::shared_ptr<util::Identifier> startPool;
    int size;

    VillageFeatureConfig(const std::string& startPool, int size);
    VillageFeatureConfig(std::shared_ptr<util::Identifier> startPool, int size);
};

} // namespace world::gen::feature
