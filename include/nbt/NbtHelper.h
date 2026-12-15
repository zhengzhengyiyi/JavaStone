#pragma once

#include "nbt/Tag.h"
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nbt {

class CompoundTag;
class IntArrayTag;

/**
 * Java net.minecraft.nbt.NbtHelper: cross-cutting helpers — entity NBT
 * matching, UUID int-array conversion, BlockPos and BlockState codecs.
 * (DataFixer update() and GameProfile helpers have no C++ counterpart.)
 */
class NbtHelper {
public:
    /** Java NbtHelper.matches: recursive subset match; lists match
     *  unordered-element-wise only when equalValue is true. */
    static bool matches(const Tag* standard, const Tag* subject,
                        bool equalValue);

    /** Java NbtHelper.fromUuid/toUuid: UUID as IntArrayTag[4]. */
    static std::shared_ptr<IntArrayTag> fromUuid(
        std::int64_t mostSigBits, std::int64_t leastSigBits);
    static std::pair<std::int64_t, std::int64_t> toUuid(const Tag* tag);

    struct BlockPos {
        int x = 0;
        int y = 0;
        int z = 0;
    };

    static BlockPos toBlockPos(const CompoundTag& tag);
    static std::shared_ptr<CompoundTag> fromBlockPos(const BlockPos& pos);

    /** Java NbtHelper.toBlockState/fromBlockState over block::Blocks. */
    static std::uint16_t toBlockState(const CompoundTag& tag);
    static std::shared_ptr<CompoundTag> fromBlockState(std::uint16_t rawId);

    /** SNBT rendering convenience (Java Tag.toString output). */
    static std::string toString(const Tag& tag) { return tag.toString(); }
};

} // namespace nbt
