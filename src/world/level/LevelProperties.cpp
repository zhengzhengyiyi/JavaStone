#include "world/level/LevelProperties.h"

namespace world::level {

LevelProperties::LevelProperties() {
    // Java LevelProperties(LevelInfo, GeneratorOptions, Lifecycle) defaults:
    // version 19133, border = WorldBorder.DEFAULT_BORDER (already the member
    // defaults), serverBrands = {"vanilla"}.
    levelInfo_.allowCommands = false;
}

void LevelProperties::addServerBrand(const std::string& brand, bool isModded) {
    serverBrands.push_back(brand);
    modded = modded || isModded;
}

} // namespace world::level
