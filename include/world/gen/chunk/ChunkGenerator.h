#pragma once

#include "world/gen/BiomeSource.h"
#include "world/gen/ChunkRandom.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace world::gen::chunk {

class ChunkGenerator {
public:
    ChunkGenerator(std::int64_t seed);
    virtual ~ChunkGenerator() = default;

    virtual void generateChunkData(int chunkX, int chunkZ,
                                  std::vector<std::uint16_t>& blocks,
                                  std::vector<std::uint8_t>& biomes) = 0;

protected:
    std::int64_t seed_;
};

} // namespace world::gen::chunk
