#pragma once

#include "world/structure/rule/RuleTest.h"

#include <memory>
#include <string>
#include <functional>

namespace world::structure {
namespace rule {

class RuleTestType {
private:
    std::string id;
    std::function<std::shared_ptr<RuleTest>()> factory;

public:
    RuleTestType(const std::string& id, std::function<std::shared_ptr<RuleTest>()> factory)
        : id(id), factory(factory) {}

    std::shared_ptr<RuleTest> create() { return factory(); }
    const std::string& getId() const { return id; }
};

namespace RuleTestTypes {
    extern std::shared_ptr<RuleTestType> ALWAYS_TRUE;
    extern std::shared_ptr<RuleTestType> BLOCK_MATCH;
    extern std::shared_ptr<RuleTestType> BLOCKSTATE_MATCH;
    extern std::shared_ptr<RuleTestType> TAG_MATCH;
    extern std::shared_ptr<RuleTestType> RANDOM_BLOCK_MATCH;
    extern std::shared_ptr<RuleTestType> RANDOM_BLOCKSTATE_MATCH;

    void initialize();
}

} // namespace rule
} // namespace world::structure
