#include "world/structure/VillageGenerator.h"
#include "world/structure/StructureContext.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/TemplateFeature.h"
#include "world/structure/PlainsVillageData.h"
#include "world/structure/DesertVillageData.h"
#include "world/structure/SavannaVillageData.h"
#include "world/structure/SnowyVillageData.h"
#include "world/structure/TaigaVillageData.h"
#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/gen/feature/VillageFeatureConfig.h"
#include "world/gen/ChunkRandom.h"
#include "util/Random.h"

#include <cmath>
#include <string>
#include <vector>

namespace world::structure {

namespace {

bool isVillageBiome(const std::string& biome) {
	return isVillageBiomeName(biome);
}

std::string getVillageStartPool(const std::string& biome) {
	if (biome == "plains") return "village/plains/town_centers";
	if (biome == "desert") return "village/desert/town_centers";
	if (biome == "savanna") return "village/savanna/town_centers";
	if (biome == "taiga") return "village/taiga/town_centers";
	if (biome == "snowy_tundra") return "village/snowy/town_centers";
	return "village/plains/town_centers"; // Default
}

std::string getVillageFolder(const std::string& biome) {
	if (biome == "desert" || biome == "desert_hills" || biome == "desert_lakes") return "desert";
	if (biome == "savanna" || biome == "savanna_plateau" ||
		biome == "shattered_savanna" || biome == "shattered_savanna_plateau") return "savanna";
	if (biome == "snowy_tundra" || biome == "snowy_taiga" || biome == "snowy_taiga_hills") return "snowy";
	if (biome == "taiga" || biome == "taiga_hills" || biome == "taiga_mountains" ||
		biome == "giant_tree_taiga" || biome == "giant_tree_taiga_hills" ||
		biome == "giant_spruce_taiga" || biome == "giant_spruce_taiga_hills") return "taiga";
	return "plains";
}

} // namespace

bool isVillageBiomeName(std::string_view biome) {
	return biome == "plains" || biome == "sunflower_plains" || biome == "desert" ||
		   biome == "savanna" || biome == "savanna_plateau" ||
		   biome == "shattered_savanna" || biome == "shattered_savanna_plateau" ||
		   biome == "taiga" || biome == "taiga_hills" || biome == "taiga_mountains" ||
		   biome == "giant_tree_taiga" || biome == "giant_tree_taiga_hills" ||
		   biome == "giant_spruce_taiga" || biome == "giant_spruce_taiga_hills" ||
		   biome == "snowy_tundra" || biome == "snowy_taiga" || biome == "snowy_taiga_hills";
}

void VillageGenerator::generate(StructureContext& context) {
	// Initialize all village data pools (used by addPieces/PoolStructurePiece)
	PlainsVillageData::initialize();
	DesertVillageData::initialize();
	SavannaVillageData::initialize();
	SnowyVillageData::initialize();
	TaigaVillageData::initialize();

	// Stamp NBT-template villages: a town centre plus a ring of houses
	// and street pieces. The full jigsaw pool pipeline (addPieces below)
	// remains for API parity but generation uses StructureTemplate.
	TemplateFeature::forEachStart(
		context,
		/*spacing*/ 32, /*separation*/ 8, /*seedModifier*/ 10387312,
		/*scanChunks*/ 4,
		[&](int wx, int wz) {
			return isVillageBiome(context.biomeAt(wx, wz).name);
		},
		[&](int startWorldX, int startWorldZ) {
			const int cx = startWorldX + 8;
			const int cz = startWorldZ + 8;
			const std::string biomeName = context.biomeAt(cx, cz).name;
			const std::string folder = getVillageFolder(biomeName);

			::Random rng = TemplateFeature::structureRandom(
				context.worldSeed, startWorldX, startWorldZ, 0x7A6E11);

			// Town centre (meeting point / plaza with well).
			const auto& centers =
				TemplateFeature::listTemplates("village/" + folder + "/town_centers");
			if (centers.empty()) return;
			const int centerRot = rng.nextInt(4);
			auto center = StructureTemplate::load(
				centers[static_cast<std::size_t>(rng.nextInt(
					static_cast<int>(centers.size())))]);
			if (!center) return;
			const int gy = TemplateFeature::groundY(context, cx, cz);
			if (gy < 0) return;
			center->place(context, cx, gy + 1, cz, centerRot, 0, true);

			// Ring of houses.
			const auto& houses =
				TemplateFeature::listTemplates("village/" + folder + "/houses");
			const auto& streets =
				TemplateFeature::listTemplates("village/" + folder + "/streets");
			const int houseCount = 6 + rng.nextInt(5);
			for (int i = 0; i < houseCount; ++i) {
				if (houses.empty()) break;
				const double angle =
					(i * 2.0 * 3.14159265358979 / houseCount) +
					rng.nextFloat() * 0.7 - 0.35;
				const int dist = 17 + rng.nextInt(10);
				const int hx = cx + static_cast<int>(std::cos(angle) * dist);
				const int hz = cz + static_cast<int>(std::sin(angle) * dist);

				auto house = StructureTemplate::load(
					houses[static_cast<std::size_t>(rng.nextInt(
						static_cast<int>(houses.size())))]);
				if (!house) continue;
				const int hgy = TemplateFeature::groundY(context, hx, hz);
				if (hgy < 0) continue;
				house->place(context, hx, hgy + 1, hz, rng.nextInt(4), 0, true);

				// Street tile roughly between centre and house.
				if (!streets.empty() && rng.nextInt(4) != 0) {
					const int mx = (cx + hx) / 2 + rng.nextInt(5) - 2;
					const int mz = (cz + hz) / 2 + rng.nextInt(5) - 2;
					auto street = StructureTemplate::load(
						streets[static_cast<std::size_t>(rng.nextInt(
							static_cast<int>(streets.size())))]);
					if (street) {
						const int mgy = TemplateFeature::groundY(context, mx, mz);
						if (mgy >= 0)
							street->place(context, mx, mgy + 1, mz, rng.nextInt(4), 0, true);
					}
				}
			}

			// Occasional lamp post near the centre.
			if (rng.nextInt(3) == 0) {
				const auto& lamps = TemplateFeature::listTemplates(
					"village/" + folder);
				for (const auto& p : lamps) {
					if (p.filename().string().find("lamp") != std::string::npos) {
						if (auto lamp = StructureTemplate::load(p)) {
							const int lx = cx + rng.nextInt(9) - 4;
							const int lz = cz + rng.nextInt(9) - 4;
							const int lgy = TemplateFeature::groundY(context, lx, lz);
							if (lgy >= 0)
								lamp->place(context, lx, lgy + 1, lz, rng.nextInt(4), 0, true);
						}
						break;
					}
				}
			}
		});
}

void VillageGenerator::addPieces(gen::chunk::ChunkGenerator* chunkGenerator, StructureManager* structureManager,
                                 const Math::BlockPos& pos, std::vector<std::shared_ptr<StructurePiece>>& pieces,
                                 gen::ChunkRandom* random, gen::feature::VillageFeatureConfig* config) {
	// Initialize all village data pools
	PlainsVillageData::initialize();
	DesertVillageData::initialize();
	SavannaVillageData::initialize();
	SnowyVillageData::initialize();
	TaigaVillageData::initialize();

	// Create piece factory for VillageGenerator::Piece
	world::structure::pool::StructurePoolBasedGenerator::PieceFactory pieceFactory = [](world::structure::StructureManager* sm, std::shared_ptr<pool::StructurePoolElement> element,
	                     const Math::BlockPos& p, int groundLevelDelta, util::BlockRotation rotation,
	                     const Math::BlockBox& box) -> std::shared_ptr<world::structure::PoolStructurePiece> {
		return std::make_shared<VillageGenerator::Piece>(sm, element, p, groundLevelDelta, rotation, box);
	};

	// Use StructurePoolBasedGenerator to add pieces
	std::mt19937 rng(random ? random->nextInt() : 0);
	pool::StructurePoolBasedGenerator::addPieces(config->startPool->toString(), config->size, pieceFactory,
	                                             chunkGenerator, structureManager, pos, pieces, rng);
}

VillageGenerator::Piece::Piece(StructureManager* structureManager,
                                std::shared_ptr<pool::StructurePoolElement> structurePoolElement,
                                const Math::BlockPos& blockPos, int i,
                                util::BlockRotation blockRotation,
                                const Math::BlockBox& blockBox)
    : PoolStructurePiece(StructurePieceTypes::VILLAGE, structureManager, structurePoolElement, blockPos, i, blockRotation, blockBox) {}

VillageGenerator::Piece::Piece(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag)
    : PoolStructurePiece(StructurePieceTypes::VILLAGE, structureManager, compoundTag) {}

} // namespace world::structure
