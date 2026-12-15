#include "nbt/NbtHelper.h"
#include "nbt/ArrayTags.h"
#include "nbt/CompoundTag.h"
#include "nbt/ListTag.h"
#include "block/Blocks.h"
#include <stdexcept>
#include <typeinfo>
#include <unordered_map>

namespace nbt {

bool NbtHelper::matches(const Tag* standard, const Tag* subject,
                        bool equalValue) {
    if (standard == subject) return true;
    if (!standard) return true;
    if (!subject) return false;
    if (typeid(*standard) != typeid(*subject)) return false;

    if (const auto* compound = dynamic_cast<const CompoundTag*>(standard)) {
        const auto* other =
            static_cast<const CompoundTag*>(subject);
        for (const auto& key : compound->getKeys()) {
            if (!matches(compound->get(key).get(),
                         other->get(key).get(), equalValue)) {
                return false;
            }
        }
        return true;
    }
    if (const auto* list = dynamic_cast<const ListTag*>(standard)) {
        if (!equalValue) return list->equals(*subject);
        const auto* other = static_cast<const ListTag*>(subject);
        if (list->isEmpty()) return other->isEmpty();
        for (std::size_t i = 0; i < list->size(); ++i) {
            const auto& element = list->get(i);
            bool found = false;
            for (std::size_t j = 0; j < other->size(); ++j) {
                if (matches(element.get(), other->get(j).get(),
                            equalValue)) {
                    found = true;
                    break;
                }
            }
            if (!found) return false;
        }
        return true;
    }
    return standard->equals(*subject);
}

std::shared_ptr<IntArrayTag> NbtHelper::fromUuid(
    std::int64_t mostSigBits, std::int64_t leastSigBits) {
    // Java DynamicSerializableUuid.toIntArray.
    return IntArrayTag::of(std::vector<std::int32_t>{
        static_cast<std::int32_t>(mostSigBits >> 32),
        static_cast<std::int32_t>(mostSigBits),
        static_cast<std::int32_t>(leastSigBits >> 32),
        static_cast<std::int32_t>(leastSigBits)});
}

std::pair<std::int64_t, std::int64_t> NbtHelper::toUuid(const Tag* tag) {
    const auto* array = dynamic_cast<const IntArrayTag*>(tag);
    if (!array) {
        throw std::invalid_argument(
            "Expected UUID-Tag to be of type TAG_Int_Array");
    }
    const auto& values = array->getValue();
    if (values.size() != 4) {
        throw std::invalid_argument("Expected UUID-Array to be of length 4");
    }
    const std::int64_t most =
        (static_cast<std::int64_t>(values[0]) << 32) |
        (static_cast<std::int64_t>(values[1]) & 0xFFFFFFFFLL);
    const std::int64_t least =
        (static_cast<std::int64_t>(values[2]) << 32) |
        (static_cast<std::int64_t>(values[3]) & 0xFFFFFFFFLL);
    return {most, least};
}

NbtHelper::BlockPos NbtHelper::toBlockPos(const CompoundTag& tag) {
    return {tag.getInt("X"), tag.getInt("Y"), tag.getInt("Z")};
}

std::shared_ptr<CompoundTag> NbtHelper::fromBlockPos(const BlockPos& pos) {
    auto tag = std::make_shared<CompoundTag>();
    tag->putInt("X", pos.x);
    tag->putInt("Y", pos.y);
    tag->putInt("Z", pos.z);
    return tag;
}

std::uint16_t NbtHelper::toBlockState(const CompoundTag& tag) {
    // Java NbtHelper.toBlockState: missing Name → AIR default state.
    static const std::uint16_t air = static_cast<std::uint16_t>(
        block::Blocks::getId("minecraft:air"));
    if (!tag.contains("Name", 8)) return air;
    const std::string name = tag.getString("Name");
    if (!block::Blocks::contains(name)) return air;
    std::unordered_map<std::string, std::string> props;
    if (tag.contains("Properties", 10)) {
        const auto properties = tag.getCompound("Properties");
        for (const auto& key : properties->getKeys()) {
            props[key] = properties->getString(key);
        }
    }
    return static_cast<std::uint16_t>(
        block::Blocks::stateId(name, props));
}

std::shared_ptr<CompoundTag> NbtHelper::fromBlockState(std::uint16_t rawId) {
    auto tag = std::make_shared<CompoundTag>();
    tag->putString("Name", block::Blocks::fromRawId(rawId).name);
    const std::string stateKey =
        block::Blocks::stateKeyOf(static_cast<block::BlockId>(rawId));
    if (!stateKey.empty()) {
        auto properties = std::make_shared<CompoundTag>();
        std::size_t start = 0;
        while (start <= stateKey.size()) {
            const auto semi = stateKey.find(';', start);
            const std::string pair = stateKey.substr(
                start, semi == std::string::npos
                           ? std::string::npos : semi - start);
            const auto eq = pair.find('=');
            if (eq != std::string::npos) {
                properties->putString(pair.substr(0, eq),
                                      pair.substr(eq + 1));
            }
            if (semi == std::string::npos) break;
            start = semi + 1;
        }
        tag->put("Properties", std::move(properties));
    }
    return tag;
}

} // namespace nbt
