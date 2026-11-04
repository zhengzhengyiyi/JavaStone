#pragma once

#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "nbt/CompoundTag.h"

#include <vector>
#include <memory>
#include <cstdint>

namespace world::structure {

class StructurePiece;
class StructureFeature;
class ChunkGenerator;
class StructureManager;
class Biome;
class ChunkPos;
class IWorld;
class Random;

class StructureStart {
private:
    std::shared_ptr<StructureFeature> feature;
    std::vector<std::shared_ptr<StructurePiece>> children;
    Math::BlockBox boundingBox;
    int chunkX;
    int chunkZ;
    std::shared_ptr<Biome> biome;
    int references = 0;
    std::shared_ptr<Random> random;

public:
    StructureStart(std::shared_ptr<StructureFeature> structureFeature, int chunkX, int chunkZ,
                   std::shared_ptr<Biome> biome, const Math::BlockBox& blockBox, int i, int64_t l);

    virtual void initialize(ChunkGenerator* chunkGenerator, StructureManager* structureManager,
                          int x, int z, std::shared_ptr<Biome> biome) = 0;

    Math::BlockBox getBoundingBox() const { return boundingBox; }
    const std::vector<std::shared_ptr<StructurePiece>>& getChildren() const { return children; }

    void generateStructure(IWorld* world, Random* random, const Math::BlockBox& boundingBox, const ChunkPos& pos);
    void setBoundingBoxFromChildren();
    std::shared_ptr<CompoundTag> toTag(int chunkX, int chunkZ);
    void method_14978(int i, Random* random, int j);
    void method_14976(Random* random, int i, int j);
    bool hasChildren() const { return !children.empty(); }
    int getChunkX() const { return chunkX; }
    int getChunkZ() const { return chunkZ; }
    Math::BlockPos getPos() const;
    bool isInExistingChunk() const;
    void incrementReferences() { ++references; }
    virtual int getReferenceCountToBeInExistingChunk() { return 1; }
    std::shared_ptr<StructureFeature> getFeature() const { return feature; }
};

} // namespace world::structure
