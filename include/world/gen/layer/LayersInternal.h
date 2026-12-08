#pragma once

// Internal declarations for the VanillaLayeredBiomeSource port.
// Mirrors net.minecraft.world.biome.layer.* factory entry points.

#include "world/gen/layer/util/Layer.h"

#include <cstdint>

namespace world::gen::layer {

// ---- Java Biome registry data used by the layers ----
// (net.minecraft.world.biome.Biome / Biomes)

enum class BiomeCategory : int {
    None, Ocean, River, Jungle, Mushroom, Plains, Desert,
    ExtremeHills, Forest, Taiga, Swamp, Mesa, Savanna, Beach, Icy,
    Nether, TheEnd
};

enum class TemperatureGroup : int { Ocean, Cold, Medium, Warm };

int biomeCategory(int id);          // Biome.getCategory(), -1 if unknown
bool biomePrecipitationIsSnow(int id); // Biome.getPrecipitation() == SNOW
int biomeParentId(int id);          // parent raw id, -1 when hasParent()==false
int modifiedParentId(int id);       // Biome.getModifiedBiome raw id, -1 if none
TemperatureGroup biomeTemperatureGroup(int id); // Biome.getTemperatureGroup()
bool areSimilar(int id1, int id2);  // BiomeLayers.areSimilar

// Ocean helpers (BiomeLayers.isOcean / isShallowOcean)
constexpr int OCEAN_ID = 0;
constexpr int WARM_OCEAN_ID = 44;
constexpr int LUKEWARM_OCEAN_ID = 45;
constexpr int COLD_OCEAN_ID = 46;
constexpr int FROZEN_OCEAN_ID = 10;
constexpr int DEEP_WARM_OCEAN_ID = 47;
constexpr int DEEP_LUKEWARM_OCEAN_ID = 48;
constexpr int DEEP_OCEAN_ID = 24;
constexpr int DEEP_COLD_OCEAN_ID = 49;
constexpr int DEEP_FROZEN_OCEAN_ID = 50;
constexpr int RIVER_ID = 7;

bool isOcean(int id);
bool isShallowOcean(int id);

// ---- Layer factories ----
// Each mirrors the Java layer's create(contextProvider.apply(salt), ...).
// `seed` is the world seed; `salt` is the contextProvider argument.

// InitLayers.cpp — ContinentLayer, OceanTemperatureLayer (InitLayer)
util::LayerFactory continentLayer(std::int64_t seed, std::int64_t salt);
util::LayerFactory oceanTemperatureLayer(std::int64_t seed, std::int64_t salt);

// ScaleLayers.cpp — ScaleLayer, IncreaseEdgeCurvatureLayer, AddIslandLayer,
// AddColdClimatesLayer
util::LayerFactory scaleLayer(bool fuzzy, std::int64_t seed, std::int64_t salt,
                              util::LayerFactory parent);
util::LayerFactory increaseEdgeCurvatureLayer(std::int64_t seed, std::int64_t salt,
                                              util::LayerFactory parent);
util::LayerFactory addIslandLayer(std::int64_t seed, std::int64_t salt,
                                  util::LayerFactory parent);
util::LayerFactory addColdClimatesLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent);

// ClimateLayers.cpp — AddClimateLayers(3), AddDeepOceanLayer,
// AddMushroomIslandLayer, SimpleLandNoiseLayer, SetBaseBiomesLayer,
// AddBambooJungleLayer, AddSunflowerPlainsLayer
util::LayerFactory addTemperateBiomesLayer(std::int64_t seed, std::int64_t salt,
                                           util::LayerFactory parent);
util::LayerFactory addCoolBiomesLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent);
util::LayerFactory addSpecialBiomesLayer(std::int64_t seed, std::int64_t salt,
                                         util::LayerFactory parent);
util::LayerFactory addDeepOceanLayer(std::int64_t seed, std::int64_t salt,
                                     util::LayerFactory parent);
util::LayerFactory addMushroomIslandLayer(std::int64_t seed, std::int64_t salt,
                                          util::LayerFactory parent);
util::LayerFactory simpleLandNoiseLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent);
util::LayerFactory setBaseBiomesLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent);
util::LayerFactory addBambooJungleLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent);
util::LayerFactory addSunflowerPlainsLayer(std::int64_t seed, std::int64_t salt,
                                           util::LayerFactory parent);

// EdgeLayers.cpp — AddEdgeBiomesLayer, EaseBiomeEdgeLayer
util::LayerFactory addEdgeBiomesLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent);
util::LayerFactory easeBiomeEdgeLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent);

// RiverLayers.cpp — NoiseToRiverLayer, SmoothenShorelineLayer, AddRiversLayer,
// ApplyOceanTemperatureLayer
util::LayerFactory noiseToRiverLayer(std::int64_t seed, std::int64_t salt,
                                     util::LayerFactory parent);
util::LayerFactory smoothenShorelineLayer(std::int64_t seed, std::int64_t salt,
                                          util::LayerFactory parent);
util::LayerFactory addRiversLayer(std::int64_t seed, std::int64_t salt,
                                  util::LayerFactory land, util::LayerFactory rivers);
util::LayerFactory applyOceanTemperatureLayer(std::int64_t seed, std::int64_t salt,
                                              util::LayerFactory land,
                                              util::LayerFactory oceanTemp);

// BiomeLayers.cpp — AddHillsLayer, CellScaleLayer, BiomeLayers.build
util::LayerFactory addHillsLayer(std::int64_t seed, std::int64_t salt,
                                 util::LayerFactory land, util::LayerFactory hills);
util::LayerFactory cellScaleLayer(std::int64_t seed, std::int64_t salt,
                                  util::LayerFactory parent);

} // namespace world::gen::layer
