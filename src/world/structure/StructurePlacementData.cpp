#include "world/structure/StructurePlacementData.h"
#include "world/structure/processor/StructureProcessor.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"
#include "util/BlockMirror.h"

#include <chrono>

namespace world::structure {

std::shared_ptr<StructurePlacementData> StructurePlacementData::copy() {
    auto copy = std::make_shared<StructurePlacementData>();
    copy->mirror = mirror;
    copy->rotation = rotation;
    copy->position = position;
    copy->ignoreEntities = ignoreEntities;
    copy->chunkPosition = chunkPosition;
    copy->boundingBox = boundingBox;
    copy->placeFluids = placeFluids;
    copy->random = random;
    copy->field_15572 = field_15572;
    copy->field_15575 = field_15575;
    copy->processors = processors;
    copy->field_16587 = field_16587;
    return copy;
}

StructurePlacementData& StructurePlacementData::setMirrored(util::BlockMirror blockMirror) {
    mirror = blockMirror;
    return *this;
}

StructurePlacementData& StructurePlacementData::setRotation(util::BlockRotation blockRotation) {
    rotation = blockRotation;
    return *this;
}

StructurePlacementData& StructurePlacementData::setPosition(const Math::BlockPos& position) {
    this->position = position;
    return *this;
}

StructurePlacementData& StructurePlacementData::setIgnoreEntities(bool bl) {
    ignoreEntities = bl;
    return *this;
}

StructurePlacementData& StructurePlacementData::setChunkPosition(std::shared_ptr<util::math::ChunkPos> chunkPosition) {
    this->chunkPosition = chunkPosition;
    return *this;
}

StructurePlacementData& StructurePlacementData::setBoundingBox(std::shared_ptr<Math::BlockBox> boundingBox) {
    this->boundingBox = boundingBox;
    return *this;
}

StructurePlacementData& StructurePlacementData::setRandom(std::shared_ptr<std::mt19937> random) {
    this->random = random;
    return *this;
}

StructurePlacementData& StructurePlacementData::method_15131(bool bl) {
    field_16587 = bl;
    return *this;
}

StructurePlacementData& StructurePlacementData::clearProcessors() {
    processors.clear();
    return *this;
}

StructurePlacementData& StructurePlacementData::addProcessor(std::shared_ptr<processor::StructureProcessor> processor) {
    processors.push_back(processor);
    return *this;
}

StructurePlacementData& StructurePlacementData::removeProcessor(std::shared_ptr<processor::StructureProcessor> processor) {
    auto it = std::find(processors.begin(), processors.end(), processor);
    if (it != processors.end()) {
        processors.erase(it);
    }
    return *this;
}

std::shared_ptr<std::mt19937> StructurePlacementData::getRandom(const Math::BlockPos* pos) {
    // Java StructurePlacementData.getRandom: an explicitly-set random
    // wins; pos==null gets a time-seeded one; otherwise a fresh Random
    // seeded by MathHelper.hashCode(pos) — deterministic per position.
    if (random != nullptr) {
        return random;
    }
    auto result = std::make_shared<std::mt19937>();
    if (pos == nullptr) {
        result->seed(static_cast<unsigned int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count()));
    } else {
        const long l = (static_cast<long>(pos->getX()) * 3129871L) ^
                       (static_cast<long>(pos->getZ()) * 116129781L) ^
                       static_cast<long>(pos->getY());
        const long h = (l * l * 42317861L + l * 11L) >> 16;
        result->seed(static_cast<unsigned int>(h));
    }
    return result;
}

std::shared_ptr<Math::BlockBox> StructurePlacementData::method_15124() {
    if (boundingBox == nullptr) {
        boundingBox = method_15117(chunkPosition);
    }
    return boundingBox;
}

std::shared_ptr<Math::BlockBox> StructurePlacementData::method_15117(std::shared_ptr<util::math::ChunkPos> chunkPos) {
    if (chunkPos == nullptr) {
        auto box = Math::BlockBox();
        box.minX = position.getX();
        box.minY = position.getY();
        box.minZ = position.getZ();
        box.maxX = position.getX();
        box.maxY = position.getY();
        box.maxZ = position.getZ();
        return std::make_shared<Math::BlockBox>(box);
    }
    int i = chunkPos->x * 16;
    int j = chunkPos->z * 16;
    auto box = Math::BlockBox();
    box.minX = i;
    box.minY = 0;
    box.minZ = j;
    box.maxX = i + 15;
    box.maxY = 255;
    box.maxZ = j + 15;
    return std::make_shared<Math::BlockBox>(box);
}

void StructurePlacementData::method_15132() {
    field_15575++;
}

std::vector<StructureBlockInfo> StructurePlacementData::method_15121(const std::vector<std::vector<StructureBlockInfo>>& list, const Math::BlockPos* blockPos) {
    if (field_15572 == nullptr) {
        if (rotation == util::BlockRotation::NONE && mirror == util::BlockMirror::NONE) {
            field_15572 = std::make_shared<int>(0);
        } else {
            int rotationIndex = static_cast<int>(rotation);
            int mirrorIndex = static_cast<int>(mirror);
            field_15572 = std::make_shared<int>(rotationIndex * 3 + mirrorIndex);
        }
    }
    return list[*field_15572];
}

} // namespace world::structure
