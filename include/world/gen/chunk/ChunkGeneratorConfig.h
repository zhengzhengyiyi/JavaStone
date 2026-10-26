#pragma once

#include <cstdint>
#include <memory>

// Forward declarations
class BlockState;
class Blocks;

namespace world {
namespace gen {
namespace chunk {

/**
 * ChunkGeneratorConfig holds configuration for chunk generation.
 * This mirrors the Java ChunkGeneratorConfig class from Minecraft.
 * Note: Currently simplified - only forward declarations for compatibility
 */
class ChunkGeneratorConfig {
public:
    ChunkGeneratorConfig();
};

} // namespace chunk
} // namespace gen
} // namespace world
