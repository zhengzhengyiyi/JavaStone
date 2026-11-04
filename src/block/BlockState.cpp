#include "block/BlockState.h"
#include "block/Blocks.h"

namespace block {

BlockState BlockState::AIR;

BlockState::BlockState()
    : block(nullptr), rawId(0) {}

BlockState::BlockState(std::shared_ptr<Block> block, int rawId)
    : block(block), rawId(rawId) {}

BlockState BlockState::rotate(util::BlockRotation rotation) const {
    BlockState result = *this;
    auto facing = result.properties.find("facing");
    if (facing == result.properties.end()) return result;

    util::math::Direction direction;
    if (facing->second == "north") direction = util::math::Direction::NORTH;
    else if (facing->second == "south") direction = util::math::Direction::SOUTH;
    else if (facing->second == "west") direction = util::math::Direction::WEST;
    else if (facing->second == "east") direction = util::math::Direction::EAST;
    else return result;

    if (rotation == util::BlockRotation::CLOCKWISE_90) {
        direction = util::math::DirectionUtils::rotateClockwise(direction);
    } else if (rotation == util::BlockRotation::COUNTERCLOCKWISE_90) {
        direction = util::math::DirectionUtils::rotateCounterclockwise(direction);
    } else if (rotation == util::BlockRotation::CLOCKWISE_180) {
        direction = util::math::DirectionUtils::getOpposite(direction);
    }
    result.properties["facing"] = util::math::DirectionUtils::toString(direction);
    return result;
}

BlockState BlockState::mirror(util::BlockMirror mirror) const {
    // Simplified - just return copy for now
    // Full implementation would call block->mirror(*this, mirror)
    return *this;
}

bool BlockState::isAir() const {
    return block == Blocks::AIR || block == nullptr;
}

bool BlockState::operator==(const BlockState& other) const {
    return rawId == other.rawId && block == other.block && properties == other.properties;
}

bool BlockState::operator!=(const BlockState& other) const {
    return !(*this == other);
}

size_t BlockState::hashCode() const {
    std::size_t result = static_cast<std::size_t>(rawId) ^
                         (reinterpret_cast<std::size_t>(block.get()) << 16);
    for (const auto& [name, value] : properties) {
        result ^= std::hash<std::string>{}(name) + 0x9e3779b9 + (result << 6) + (result >> 2);
        result ^= std::hash<std::string>{}(value) + 0x9e3779b9 + (result << 6) + (result >> 2);
    }
    return result;
}

} // namespace block

// Initialize static AIR after Blocks are initialized
namespace {
    struct BlockStateInitializer {
        BlockStateInitializer() {
            block::BlockState::AIR = block::BlockState(block::Blocks::AIR, 0);
        }
    } g_blockStateInitializer;
}

