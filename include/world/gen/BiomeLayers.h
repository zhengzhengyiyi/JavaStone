#pragma once

// Port of net.minecraft.world.biome.source.VanillaLayeredBiomeSource —
// the Java 1.14.4 layered biome generator (BiomeLayers.build stack).
// Produces the same biome layout as vanilla for a given world seed.

#include "world/gen/layer/util/Layer.h"

#include <cstdint>
#include <memory>

namespace world::gen {

// The two samplers VanillaLayeredBiomeSource exposes:
//   noiseGen — biomeSampler, used by getBiomeForNoiseGen (terrain heights)
//   cell     — biomeLayer (CellScaleLayer), used by getBiome (surface,
//              decorations, biome array)
// Sampled values are Java Registry.BIOME raw ids (low 8 bits); the
// AddSpecialBiomesLayer variant nibble is already resolved by
// SetBaseBiomesLayer before values leave the stack.
struct LayeredBiomeSamplers {
    layer::util::Sampler noiseGen;
    layer::util::Sampler cell;
};

// Builds (once per call) the full layer stack — callers should use the
// cached accessor below instead of calling this per chunk.
LayeredBiomeSamplers buildLayeredBiomeSamplers(std::int64_t seed);

// Returns the process-wide layered biome samplers for `seed`, building
// them on first use. Thread-safe.
const LayeredBiomeSamplers& layeredBiomes(std::int64_t seed);

} // namespace world::gen
