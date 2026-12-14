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
// them on first use. Thread-safe. The shared_ptr keeps the sampler set
// alive for the caller even if clearLayeredBiomeCache() evicts it
// mid-use (parallel seed searches clear the cache while other threads
// are still sampling).
std::shared_ptr<const LayeredBiomeSamplers> layeredBiomes(std::int64_t seed);

// Drops every cached per-seed sampler set. Long-running batch jobs that
// evaluate many seeds (e.g. the speedrun seed search) call this
// periodically so the cache can't grow without bound.
void clearLayeredBiomeCache();

} // namespace world::gen
