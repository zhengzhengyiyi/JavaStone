#include "world/structure/VillageGenerator.h"
#include "world/structure/StructureContext.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/PlainsVillageData.h"
#include "world/structure/DesertVillageData.h"
#include "world/structure/SavannaVillageData.h"
#include "world/structure/SnowyVillageData.h"
#include "world/structure/TaigaVillageData.h"
#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/gen/feature/VillageFeatureConfig.h"
#include "world/gen/ChunkRandom.h"

#include <string>

namespace world::structure {

namespace {

bool isVillageBiome(const std::string& biome) {
	return biome == "plains" || biome == "desert" || biome == "savanna" ||
		   biome == "taiga" || biome == "snowy_tundra";
}

std::string getVillageStartPool(const std::string& biome) {
	if (biome == "plains") return "village/plains/town_centers";
	if (biome == "desert") return "village/desert/town_centers";
	if (biome == "savanna") return "village/savanna/town_centers";
	if (biome == "taiga") return "village/taiga/town_centers";
	if (biome == "snowy_tundra") return "village/snowy/town_centers";
	return "village/plains/town_centers"; // Default
}

} // namespace

void VillageGenerator::generate(StructureContext& context) {
	if (!context.biomeAt || context.width <= 0 || context.depth <= 0) return;

	// Initialize all village data pools
	PlainsVillageData::initialize();
	DesertVillageData::initialize();
	SavannaVillageData::initialize();
	SnowyVillageData::initialize();
	TaigaVillageData::initialize();

	const int minChunkX = StructureFeature::floorDiv(context.originX, 16) - 1;
	const int minChunkZ = StructureFeature::floorDiv(context.originZ, 16) - 1;
	const int maxChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, 16) + 1;
	const int maxChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, 16) + 1;
	for (int chunkZ = minChunkZ; chunkZ <= maxChunkZ; ++chunkZ) {
		for (int chunkX = minChunkX; chunkX <= maxChunkX; ++chunkX) {
			const auto [startX, startZ] = StructureFeature::getSpacedStartChunk(
				context.worldSeed, chunkX, chunkZ, 32, 8, 10387312);
			if (startX != chunkX || startZ != chunkZ ||
				!isVillageBiome(context.biomeAt(chunkX * 16 + 9, chunkZ * 16 + 9).name)) continue;

			// TODO: Use StructurePoolBasedGenerator to generate the village
			// This requires implementing the full structure pool system with:
			// - Structure loading from NBT files
			// - Jigsaw block connection logic
			// - Recursive piece expansion
			// For now, we've set up the structure pools which can be used once
			// the full system is implemented.
		}
	}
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
