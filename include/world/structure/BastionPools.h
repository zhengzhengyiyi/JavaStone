#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace world::structure::bastion {

// Java RuleTest / PosRuleTest counterparts used by bastion pool
// processors (RandomBlockMatchRuleTest, AlwaysTrueRuleTest,
// AxisAlignedLinearPosRuleTest).
struct RuleTest {
    enum class Type { kAlwaysTrue, kRandomBlockMatch, kAxisAlignedLinearPos };
    Type type = Type::kAlwaysTrue;
    std::string block;      // kRandomBlockMatch: "minecraft:..."
    float chance = 1.0f;    // kRandomBlockMatch
    float minChance = 0.0f; // kAxisAlignedLinearPos
    float maxChance = 1.0f;
    int minDistance = 0;
    int maxDistance = 1;
    int axis = 1;           // Direction.Axis ordinal: X=0, Y=1, Z=2
};

struct ProcessorRule {
    RuleTest input;
    RuleTest location;
    bool hasPosition = false;
    RuleTest position;
    std::string output;     // "minecraft:..." default-state block
};

// One RuleStructureProcessor: its rules are tried in order and the
// first match wins.
struct Processor {
    std::vector<ProcessorRule> rules;
};

struct PoolElement {
    std::string location;   // template id, "bastion/..." (no .nbt)
    std::string processorKey; // key into the shared processor table
};

struct Pool {
    std::string id;
    std::string fallback;   // terminators pool id
    // Elements expanded by weight (Java StructurePool duplicates each
    // element `weight` times so getRandomElement is a plain nextInt).
    std::vector<PoolElement> elements;
};

class BastionPools {
public:
    // Loads data/minecraft/worldgen/bastion_pools.json once.
    static void initialize();

    // nullptr models Java StructurePool.INVALID; the "empty" pool is a
    // valid pool with zero elements (StructurePool.EMPTY).
    static const Pool* get(const std::string& id);

    // Shared RuleStructureProcessor lists keyed by the JSON id ("p0"...).
    static const std::vector<Processor>* processors(const std::string& key);

private:
    static bool loaded_;
    static std::unordered_map<std::string, Pool> pools_;
    static std::unordered_map<std::string, std::vector<Processor>> processors_;
};

} // namespace world::structure::bastion
