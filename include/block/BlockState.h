#pragma once

#include "block/Block.h"
#include "util/BlockRotation.h"
#include "util/BlockMirror.h"
#include "util/math/Direction.h"

#include <memory>
#include <unordered_map>
#include <string>
#include <functional>
#include <utility>

namespace block {

class BlockState {
private:
    std::shared_ptr<Block> block;
    int rawId;
    std::unordered_map<std::string, std::string> properties;

public:
    BlockState();
    BlockState(std::shared_ptr<Block> block, int rawId = 0);

    std::shared_ptr<Block> getBlock() const { return block; }
    int getRawId() const { return rawId; }
    void setRawId(int id) { rawId = id; }
    void setProperty(const std::string& name, std::string value) { properties[name] = std::move(value); }
    std::string getProperty(const std::string& name) const {
        const auto found = properties.find(name);
        return found == properties.end() ? std::string{} : found->second;
    }
    const std::unordered_map<std::string, std::string>& getProperties() const { return properties; }

    BlockState rotate(util::BlockRotation rotation) const;
    BlockState mirror(util::BlockMirror mirror) const;

    bool isAir() const;
    bool operator==(const BlockState& other) const;
    bool operator!=(const BlockState& other) const;

    size_t hashCode() const;

    // Template method for getting/setting properties (simplified)
    template<typename T>
    T get(const std::string& property) const {
        // TODO: Implement property system
        return T();
    }

    template<typename T>
    void set(const std::string& property, const T& value) {
        // TODO: Implement property system
    }

    static BlockState AIR;
};

} // namespace block

namespace std {
    template<>
    struct hash<block::BlockState> {
        size_t operator()(const block::BlockState& state) const {
            return state.hashCode();
        }
    };
}
