#pragma once

#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"
#include "world/structure/processor/StructureProcessor.h"
#include "util/Identifier.h"

#include <vector>
#include <memory>
#include <random>
#include <utility>
#include <string>

namespace world::structure {

class StructureManager;

namespace pool {

class StructurePoolElement;

class StructurePool {
public:
    enum class Projection {
        TERRAIN_MATCHING,
        RIGID
    };

private:
    std::shared_ptr<util::Identifier> id;
    std::vector<std::pair<std::shared_ptr<StructurePoolElement>, int>> elementCounts;
    std::vector<std::shared_ptr<StructurePoolElement>> elements;
    std::shared_ptr<util::Identifier> terminatorsId;
    Projection projection;
    int field_18707 = INT_MIN;

public:
    static std::shared_ptr<StructurePool> EMPTY;
    static std::shared_ptr<StructurePool> INVALID;

    StructurePool(std::shared_ptr<util::Identifier> id, std::shared_ptr<util::Identifier> terminatorsId,
                 const std::vector<std::pair<std::shared_ptr<StructurePoolElement>, int>>& elementCounts,
                 Projection projection);

    int method_19309(StructureManager* structureManager);
    std::shared_ptr<util::Identifier> getTerminatorsId() const { return terminatorsId; }
    std::shared_ptr<StructurePoolElement> getRandomElement(std::mt19937& random);
    std::vector<std::shared_ptr<StructurePoolElement>> getElementIndicesInRandomOrder(std::mt19937& random);
    std::shared_ptr<util::Identifier> getId() const { return id; }
    int getElementCount() const { return elements.size(); }
    Projection getProjection() const { return projection; }

    static std::vector<std::shared_ptr<processor::StructureProcessor>> getProcessorsForProjection(Projection projection);
    static Projection getById(const std::string& id);
};

} // namespace pool
} // namespace world::structure
