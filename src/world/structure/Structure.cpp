#include "world/structure/Structure.h"
#include "world/structure/StructurePlacementData.h"
#include "world/structure/processor/CollisionView.h"
#include "world/structure/processor/StructureProcessor.h"
#include "nbt/CompoundTag.h"
#include "nbt/ListTag.h"
#include "block/BlockState.h"
#include "util/math/Direction.h"
#include <algorithm>

namespace world::structure {

Structure::Structure() {
    boundingBox.minX = 0;
    boundingBox.minY = 0;
    boundingBox.minZ = 0;
    boundingBox.maxX = 0;
    boundingBox.maxY = 0;
    boundingBox.maxZ = 0;
}

void Structure::rotate(util::BlockRotation rotation) {
    // TODO: Implement rotation
    (void)rotation;
}

void Structure::mirror(util::BlockMirror mirror) {
    // TODO: Implement mirroring
    (void)mirror;
}

void Structure::setBlockInfos(const std::vector<StructureBlockInfo>& infos) {
    palette = infos;
}

Math::BlockPos Structure::transformAround(const Math::BlockPos& pos,
                                          util::BlockMirror mirror,
                                          util::BlockRotation rotation,
                                          const Math::BlockPos& pivot) {
    int i = pos.getX();
    int j = pos.getY();
    int k = pos.getZ();
    bool mirrored = true;
    switch (mirror) {
        case util::BlockMirror::LEFT_RIGHT: k = -k; break;
        case util::BlockMirror::FRONT_BACK: i = -i; break;
        default: mirrored = false; break;
    }
    int l = pivot.getX();
    int m = pivot.getZ();
    switch (rotation) {
        case util::BlockRotation::CLOCKWISE_180:
            return Math::BlockPos(l + l - i, j, m + m - k);
        case util::BlockRotation::COUNTERCLOCKWISE_90:
            return Math::BlockPos(l - m + k, j, l + m - i);
        case util::BlockRotation::CLOCKWISE_90:
            return Math::BlockPos(l + m - k, j, m - l + i);
        default:
            return mirrored ? Math::BlockPos(i, j, k) : pos;
    }
}

Math::BlockPos Structure::transform(const StructurePlacementData& data,
                                    const Math::BlockPos& pos) {
    return transformAround(pos, data.getMirror(), data.getRotation(),
                           data.getPosition());
}

std::vector<StructureBlockInfo> Structure::process(
    processor::CollisionView* world,
    const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    StructurePlacementData& placementData,
    const std::vector<StructureBlockInfo>& infos) {
    std::vector<StructureBlockInfo> result;
    for (const auto& info : infos) {
        Math::BlockPos transformedPos =
            transform(placementData, info.pos).add(pos);
        std::shared_ptr<StructureBlockInfo> info2 =
            std::make_shared<StructureBlockInfo>(
                transformedPos, info.state,
                info.tag ? std::dynamic_pointer_cast<nbt::CompoundTag>(
                               info.tag->copy())
                         : nullptr);
        for (const auto& processor : placementData.getProcessors()) {
            if (!info2) break;
            info2 = processor->process(world, pos, pos2, info, *info2,
                                       placementData);
        }
        if (info2) result.push_back(*info2);
    }
    return result;
}

std::shared_ptr<Structure> Structure::read(std::shared_ptr<nbt::CompoundTag> nbt) {
    auto structure = std::make_shared<Structure>();
    
    // Read size
    auto sizeTag = nbt->getList("size", 3);
    if (sizeTag && sizeTag->size() >= 3) {
        // sizeTag contains width, height, depth
    }
    
    // Read blocks
    auto blocksTag = nbt->getList("blocks", 10);
    if (blocksTag) {
        for (int i = 0; i < blocksTag->size(); ++i) {
            auto blockNbt = std::dynamic_pointer_cast<nbt::CompoundTag>(blocksTag->get(i));
            if (blockNbt) {
                // Parse block info
            }
        }
    }
    
    // Read palette
    auto paletteTag = nbt->getList("palette", 10);
    if (paletteTag) {
        for (int i = 0; i < paletteTag->size(); ++i) {
            auto paletteEntry = std::dynamic_pointer_cast<nbt::CompoundTag>(paletteTag->get(i));
            if (paletteEntry) {
                // Parse palette entry to BlockState
            }
        }
    }
    
    return structure;
}

} // namespace world::structure
