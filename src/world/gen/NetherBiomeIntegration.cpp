#include "world/gen/NetherBiomeRegistry.h"

#include "block/Blocks.h"

namespace world::gen {

std::uint8_t netherBiomeMapId(std::int64_t seed, int worldX, int worldZ) {
    return static_cast<std::uint8_t>(netherBiomeIdForCoordinates(seed, worldX, worldZ));
}

} // namespace world::gen
