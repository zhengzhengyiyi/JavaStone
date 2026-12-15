#include "world/structure/pool/StructurePool.h"
#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/processor/GravityStructureProcessor.h"

namespace world::structure {
namespace pool {

std::shared_ptr<StructurePool> StructurePool::EMPTY = nullptr;
std::shared_ptr<StructurePool> StructurePool::INVALID = nullptr;

StructurePool::StructurePool(std::shared_ptr<util::Identifier> id, std::shared_ptr<util::Identifier> terminatorsId,
                             const std::vector<std::pair<std::shared_ptr<StructurePoolElement>, int>>& elementCounts,
                             Projection projection)
    : id(id), terminatorsId(terminatorsId), projection(projection), field_18707(INT_MIN) {
    for (const auto& pair : elementCounts) {
        for (int i = 0; i < pair.second; ++i) {
            auto element = pair.first;
            element->setProjection(std::make_shared<Projection>(projection));
            elements.push_back(element);
        }
    }
}

int StructurePool::method_19309(StructureManager* structureManager) {
    if (field_18707 == INT_MIN) {
        int maxY = 0;
        for (const auto& element : elements) {
            auto box = element->getBoundingBox(structureManager, Math::BlockPos(0, 0, 0), util::BlockRotation::NONE);
            int height = box.maxY - box.minY + 1;
            if (height > maxY) {
                maxY = height;
            }
        }
        field_18707 = maxY;
    }
    return field_18707;
}

std::shared_ptr<StructurePoolElement> StructurePool::getRandomElement(std::mt19937& random) {
    std::uniform_int_distribution<int> dist(0, elements.size() - 1);
    return elements[dist(random)];
}

std::vector<std::shared_ptr<StructurePoolElement>> StructurePool::getElementIndicesInRandomOrder(std::mt19937& random) {
    std::vector<std::shared_ptr<StructurePoolElement>> shuffled = elements;
    std::shuffle(shuffled.begin(), shuffled.end(), random);
    return shuffled;
}

std::vector<std::shared_ptr<processor::StructureProcessor>> StructurePool::getProcessorsForProjection(Projection projection) {
    // TODO: Fix inheritance relationship and return actual processors
    return {};
}

StructurePool::Projection StructurePool::getById(const std::string& id) {
    if (id == "terrain_matching") return Projection::TERRAIN_MATCHING;
    if (id == "rigid") return Projection::RIGID;
    return Projection::RIGID;
}

} // namespace pool
} // namespace world::structure
