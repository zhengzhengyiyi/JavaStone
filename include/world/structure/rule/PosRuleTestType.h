#pragma once

#include "world/structure/rule/PosRuleTest.h"

#include <memory>
#include <string>
#include <functional>

namespace world::structure {
namespace rule {

class PosRuleTestType {
private:
    std::string id;
    std::function<std::shared_ptr<PosRuleTest>()> factory;

public:
    PosRuleTestType(const std::string& id, std::function<std::shared_ptr<PosRuleTest>()> factory)
        : id(id), factory(factory) {}

    std::shared_ptr<PosRuleTest> create() { return factory(); }
    const std::string& getId() const { return id; }
};

namespace PosRuleTestTypes {
    extern std::shared_ptr<PosRuleTestType> ALWAYS_TRUE;
    extern std::shared_ptr<PosRuleTestType> LINEAR_POS;
    extern std::shared_ptr<PosRuleTestType> AXIS_ALIGNED_LINEAR_POS;

    void initialize();
}

} // namespace rule
} // namespace world::structure
