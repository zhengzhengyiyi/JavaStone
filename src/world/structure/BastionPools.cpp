#include "world/structure/BastionPools.h"

#include "util/text/JsonValue.h"

#include <fstream>
#include <sstream>

namespace world::structure::bastion {

bool BastionPools::loaded_ = false;
std::unordered_map<std::string, Pool> BastionPools::pools_;
std::unordered_map<std::string, std::vector<Processor>> BastionPools::processors_;

namespace {

bastion::RuleTest parseRuleTest(const Texts::JsonValue& json) {
    bastion::RuleTest test;
    const std::string type = json.contains("type")
        ? json.at("type").asString() : "always_true";
    if (type == "random_block_match") {
        test.type = bastion::RuleTest::Type::kRandomBlockMatch;
        test.block = json.contains("block") ? json.at("block").asString() : "";
        test.chance = static_cast<float>(
            json.contains("chance") ? json.at("chance").asNumber() : 1.0);
    } else if (type == "axis_aligned_linear_pos") {
        test.type = bastion::RuleTest::Type::kAxisAlignedLinearPos;
        test.minChance = static_cast<float>(
            json.contains("min_chance") ? json.at("min_chance").asNumber() : 0.0);
        test.maxChance = static_cast<float>(
            json.contains("max_chance") ? json.at("max_chance").asNumber() : 1.0);
        test.minDistance = static_cast<int>(
            json.contains("min_dist") ? json.at("min_dist").asNumber() : 0);
        test.maxDistance = static_cast<int>(
            json.contains("max_dist") ? json.at("max_dist").asNumber() : 1);
        const std::string axis = json.contains("axis")
            ? json.at("axis").asString() : "y";
        test.axis = axis == "x" ? 0 : axis == "z" ? 2 : 1;
    } else {
        test.type = bastion::RuleTest::Type::kAlwaysTrue;
    }
    return test;
}

bastion::ProcessorRule parseProcessorRule(const Texts::JsonValue& json) {
    bastion::ProcessorRule rule;
    rule.input = parseRuleTest(json.at("input"));
    rule.location = parseRuleTest(json.at("location"));
    if (json.contains("position")) {
        rule.hasPosition = true;
        rule.position = parseRuleTest(json.at("position"));
    }
    rule.output = json.contains("output") ? json.at("output").asString() : "";
    return rule;
}

} // namespace

void BastionPools::initialize() {
    if (loaded_) return;
    loaded_ = true;
    pools_["empty"] = Pool{"empty", "empty", {}};
    pools_["invalid"] = Pool{"invalid", "invalid", {}};

    std::ifstream in("data/minecraft/worldgen/bastion_pools.json");
    if (!in) return;
    std::stringstream ss;
    ss << in.rdbuf();
    Texts::JsonValue root;
    try {
        root = Texts::JsonValue::parse(ss.str());
    } catch (...) {
        return;
    }
    if (!root.contains("processors")) return;
    for (const auto& [key, value] : root.at("processors").asObject()) {
        std::vector<Processor> list;
        for (const auto& procJson : value.asArray()) {
            Processor proc;
            if (procJson.contains("rules")) {
                for (const auto& ruleJson : procJson.at("rules").asArray())
                    proc.rules.push_back(parseProcessorRule(ruleJson));
            }
            list.push_back(std::move(proc));
        }
        processors_[key] = std::move(list);
    }
    if (!root.contains("pools")) return;
    for (const auto& poolJson : root.at("pools").asArray()) {
        Pool pool;
        pool.id = poolJson.contains("id") ? poolJson.at("id").asString() : "";
        pool.fallback = poolJson.contains("fallback")
            ? poolJson.at("fallback").asString() : "empty";
        if (pool.id.empty()) continue;
        if (poolJson.contains("elements")) {
            for (const auto& elemJson : poolJson.at("elements").asArray()) {
                PoolElement elem;
                elem.location = elemJson.contains("template")
                    ? elemJson.at("template").asString() : "";
                if (elemJson.contains("processors"))
                    elem.processorKey = elemJson.at("processors").asString();
                const int weight = elemJson.contains("weight")
                    ? static_cast<int>(elemJson.at("weight").asNumber()) : 1;
                for (int i = 0; i < weight; ++i)
                    pool.elements.push_back(elem);
            }
        }
        pools_[pool.id] = std::move(pool);
    }
}

const Pool* BastionPools::get(const std::string& id) {
    initialize();
    // Java REGISTRY.get strips nothing — ids are looked up verbatim;
    // callers pass "minecraft:bastion/..." which we normalise.
    std::string key = id;
    if (key.rfind("minecraft:", 0) == 0) key.erase(0, 10);
    const auto it = pools_.find(key);
    if (it == pools_.end()) {
        // "empty" is valid-but-empty; anything else is INVALID.
        if (key == "empty") return &pools_["empty"];
        return nullptr;
    }
    return &it->second;
}

const std::vector<Processor>* BastionPools::processors(const std::string& key) {
    initialize();
    const auto it = processors_.find(key);
    return it == processors_.end() ? nullptr : &it->second;
}

} // namespace world::structure::bastion
