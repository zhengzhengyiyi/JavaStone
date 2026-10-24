#pragma once

#include <string>

namespace world {
namespace level {

class LevelGeneratorType {
public:
    static LevelGeneratorType DEFAULT;
    static LevelGeneratorType FLAT;
    static LevelGeneratorType LARGE_BIOMES;
    static LevelGeneratorType AMPLIFIED;
    static LevelGeneratorType CUSTOMIZED;
    static LevelGeneratorType BUFFET;
    static LevelGeneratorType DEBUG_ALL_BLOCK_STATES;
    static LevelGeneratorType DEFAULT_1_1;
    static LevelGeneratorType* TYPES[16];

    const std::string& getName() const { return name_; }
    const std::string& getStoredName() const { return storedName_; }
    int getVersion() const { return version_; }
    int getId() const { return id_; }
    bool isVersioned() const { return versioned_; }
    LevelGeneratorType& setVersioned();

    static LevelGeneratorType* getTypeFromName(const std::string& name);

    LevelGeneratorType(int id, const std::string& name);
    LevelGeneratorType(int id, const std::string& name, int version);
    LevelGeneratorType(int id, const std::string& name, const std::string& storedName, int version);

private:
    int id_;
    std::string name_;
    std::string storedName_;
    int version_;
    bool versioned_ = false;
};

} // namespace level
} // namespace world
