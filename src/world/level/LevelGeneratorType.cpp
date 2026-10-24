#include "world/level/LevelGeneratorType.h"

namespace world {
namespace level {

LevelGeneratorType* LevelGeneratorType::TYPES[16] = {};

LevelGeneratorType::LevelGeneratorType(int id, const std::string& name)
    : LevelGeneratorType(id, name, name, 0) {}

LevelGeneratorType::LevelGeneratorType(int id, const std::string& name, int version)
    : LevelGeneratorType(id, name, name, version) {}

LevelGeneratorType::LevelGeneratorType(int id, const std::string& name, const std::string& storedName, int version)
    : id_(id), name_(name), storedName_(storedName), version_(version) {
    TYPES[id] = this;
}

LevelGeneratorType& LevelGeneratorType::setVersioned() {
    versioned_ = true;
    return *this;
}

LevelGeneratorType LevelGeneratorType::DEFAULT(0, "default", 1);
LevelGeneratorType LevelGeneratorType::FLAT(1, "flat");
LevelGeneratorType LevelGeneratorType::LARGE_BIOMES(2, "largeBiomes");
LevelGeneratorType LevelGeneratorType::AMPLIFIED(3, "amplified");
LevelGeneratorType LevelGeneratorType::CUSTOMIZED(4, "customized", "normal", 0);
LevelGeneratorType LevelGeneratorType::BUFFET(5, "buffet");
LevelGeneratorType LevelGeneratorType::DEBUG_ALL_BLOCK_STATES(6, "debug_all_block_states");
LevelGeneratorType LevelGeneratorType::DEFAULT_1_1(8, "default_1_1", 0);

namespace {
struct LevelGeneratorTypeInit {
    LevelGeneratorTypeInit() {
        LevelGeneratorType::DEFAULT.setVersioned();
    }
};
const LevelGeneratorTypeInit kInit;
}

LevelGeneratorType* LevelGeneratorType::getTypeFromName(const std::string& name) {
    for (LevelGeneratorType* type : TYPES) {
        if (type != nullptr && type->getName() == name) return type;
    }
    return &DEFAULT;
}

} // namespace level
} // namespace world
