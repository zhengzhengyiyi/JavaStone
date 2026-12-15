#include "nbt/ListTag.h"
#include "nbt/ArrayTags.h"
#include "nbt/CompoundTag.h"
#include "nbt/DataStreams.h"
#include "nbt/PositionTracker.h"
#include "nbt/Tags.h"
#include <stdexcept>

namespace nbt {
namespace detail {

// Java ListTag.READER
std::shared_ptr<Tag> readListTag(DataInput& in, int depth, PositionTracker& t) {
    t.add(296);
    if (depth > 512) {
        throw std::runtime_error(
            "Tried to read NBT tag with too high complexity, depth > 512");
    }
    const std::int8_t elementType = in.readByte();
    const std::int32_t size = in.readInt();
    if (elementType == 0 && size > 0) {
        throw std::runtime_error("Missing type on ListTag");
    }
    t.add(32 * static_cast<std::int64_t>(size));
    const TagReader& elementReader = TagReaders::of(elementType);
    std::vector<std::shared_ptr<Tag>> values;
    values.reserve(static_cast<std::size_t>(size));
    for (std::int32_t i = 0; i < size; ++i) {
        values.push_back(elementReader.read(in, depth + 1, t));
    }
    return ListTag::of(std::move(values), elementType);
}

} // namespace detail

ListTag::ListTag() = default;

std::shared_ptr<ListTag> ListTag::of(
    std::vector<std::shared_ptr<Tag>> tags, int elementType) {
    auto list = std::make_shared<ListTag>();
    list->tags_ = std::move(tags);
    list->elementType_ = elementType;
    return list;
}

void ListTag::write(DataOutput& output) const {
    // Java write(): recompute type from first element; 0 when empty.
    const int type = tags_.empty() ? 0 : tags_.front()->getType();
    output.writeByte(static_cast<std::int8_t>(type));
    output.writeInt(static_cast<std::int32_t>(tags_.size()));
    for (const auto& tag : tags_) tag->write(output);
}

std::shared_ptr<Tag> ListTag::copy() const {
    // Java copy(): immutable element readers share elements, mutable copy.
    const bool immutable = TagReaders::of(elementType_).immutable;
    auto result = std::make_shared<ListTag>();
    result->elementType_ = elementType_;
    result->tags_.reserve(tags_.size());
    for (const auto& tag : tags_) {
        result->tags_.push_back(immutable ? tag : tag->copy());
    }
    return result;
}

const TagReader& ListTag::getReader() const { return TagReaders::of(9); }

std::string ListTag::toString() const {
    std::string out = "[";
    for (std::size_t i = 0; i < tags_.size(); ++i) {
        if (i) out += ',';
        out += tags_[i]->toString();
    }
    return out + ']';
}

bool ListTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const ListTag*>(&other);
    if (!o || o->tags_.size() != tags_.size()) return false;
    for (std::size_t i = 0; i < tags_.size(); ++i) {
        const auto& a = tags_[i];
        const auto& b = o->tags_[i];
        if (!a || !b) {
            if (a != b) return false;
            continue;
        }
        if (!a->equals(*b)) return false;
    }
    return true;
}

bool ListTag::canAdd(const Tag* tag) const {
    if (!tag || tag->getType() == 0) return false;
    if (elementType_ == 0) return true;
    return elementType_ == tag->getType();
}

void ListTag::forgetTypeIfEmpty() {
    if (tags_.empty()) elementType_ = 0;
}

bool ListTag::add(std::shared_ptr<Tag> tag) {
    if (!canAdd(tag.get())) return false;
    if (elementType_ == 0) elementType_ = tag->getType();
    tags_.push_back(std::move(tag));
    return true;
}

bool ListTag::addAt(std::size_t index, std::shared_ptr<Tag> tag) {
    if (index > tags_.size() || !canAdd(tag.get())) return false;
    if (elementType_ == 0) elementType_ = tag->getType();
    tags_.insert(tags_.begin() + static_cast<std::ptrdiff_t>(index),
                 std::move(tag));
    return true;
}

bool ListTag::set(std::size_t index, std::shared_ptr<Tag> tag) {
    if (index >= tags_.size() || !canAdd(tag.get())) return false;
    if (elementType_ == 0) elementType_ = tag->getType();
    tags_[index] = std::move(tag);
    return true;
}

std::shared_ptr<Tag> ListTag::remove(std::size_t index) {
    if (index >= tags_.size()) return nullptr;
    auto removed = tags_[index];
    tags_.erase(tags_.begin() + static_cast<std::ptrdiff_t>(index));
    forgetTypeIfEmpty();
    return removed;
}

void ListTag::clear() {
    tags_.clear();
    elementType_ = 0;
}

std::shared_ptr<Tag> ListTag::get(std::size_t index) const {
    return index < tags_.size() ? tags_[index] : nullptr;
}

std::shared_ptr<CompoundTag> ListTag::getCompound(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 10) {
        return std::dynamic_pointer_cast<CompoundTag>(tag);
    }
    return std::make_shared<CompoundTag>();
}

std::shared_ptr<ListTag> ListTag::getList(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 9) {
        return std::dynamic_pointer_cast<ListTag>(tag);
    }
    return std::make_shared<ListTag>();
}

std::int16_t ListTag::getShort(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 2) {
        return static_cast<const ShortTag*>(tag.get())->getValue();
    }
    return 0;
}

std::int32_t ListTag::getInt(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 3) {
        return static_cast<const IntTag*>(tag.get())->getValue();
    }
    return 0;
}

std::vector<std::int32_t> ListTag::getIntArray(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 11) {
        return static_cast<const IntArrayTag*>(tag.get())->getValue();
    }
    return {};
}

double ListTag::getDouble(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 6) {
        return static_cast<const DoubleTag*>(tag.get())->getValue();
    }
    return 0.0;
}

float ListTag::getFloat(std::size_t index) const {
    const auto& tag = get(index);
    if (tag && tag->getType() == 5) {
        return static_cast<const FloatTag*>(tag.get())->getValue();
    }
    return 0.0f;
}

std::string ListTag::getString(std::size_t index) const {
    const auto& tag = get(index);
    if (!tag) return "";
    if (tag->getType() == 8) return tag->asString();
    return tag->toString();
}

bool ListTag::contains(const Tag& tag) const {
    for (const auto& element : tags_) {
        if (element && element->equals(tag)) return true;
    }
    return false;
}

} // namespace nbt
