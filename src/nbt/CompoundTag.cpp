#include "nbt/CompoundTag.h"
#include "nbt/ArrayTags.h"
#include "nbt/DataStreams.h"
#include "nbt/ListTag.h"
#include "nbt/PositionTracker.h"
#include "nbt/Tags.h"
#include "TagReaderFns.h"
#include <regex>
#include <stdexcept>

namespace nbt {
namespace detail {

// Java CompoundTag.READER
std::shared_ptr<Tag> readCompoundTag(DataInput& in, int depth,
                                     PositionTracker& t) {
    t.add(384);
    if (depth > 512) {
        throw std::runtime_error(
            "Tried to read NBT tag with too high complexity, depth > 512");
    }
    auto tag = std::make_shared<CompoundTag>();
    for (;;) {
        const std::int8_t type = in.readByte();
        if (type == 0) break;
        const std::string key = in.readUTF();
        t.add(224 + 16 * static_cast<std::int64_t>(key.size()));
        const TagReader& reader = TagReaders::of(type);
        auto value = reader.read(in, depth + 1, t);
        if (tag->put(key, value)) {
            t.add(288);
        }
    }
    return tag;
}

} // namespace detail

namespace {

const std::regex& keyPattern() {
    static const std::regex pattern("[A-Za-z0-9._+-]+");
    return pattern;
}

} // namespace

CompoundTag::CompoundTag() = default;

void CompoundTag::write(DataOutput& output) const {
    // Java CompoundTag.write + private write(key, tag, output): a type-0
    // (EndTag) entry writes a bare 0 byte which terminates the compound.
    for (const auto& [key, tag] : tags_) {
        output.writeByte(static_cast<std::int8_t>(tag->getType()));
        if (tag->getType() == 0) continue;  // acts as terminator
        output.writeUTF(key);
        tag->write(output);
    }
    output.writeByte(0);
}

std::shared_ptr<Tag> CompoundTag::copy() const {
    auto copy = std::make_shared<CompoundTag>();
    for (const auto& [key, tag] : tags_) {
        copy->tags_[key] = tag ? tag->copy() : nullptr;
    }
    return copy;
}

const TagReader& CompoundTag::getReader() const {
    return TagReaders::of(10);
}

std::string CompoundTag::toString() const {
    std::string out = "{";
    bool first = true;
    for (const auto& [key, tag] : tags_) {
        if (!first) out += ',';
        first = false;
        out += escapeTagKey(key);
        out += ':';
        out += tag->toString();
    }
    return out + '}';
}

bool CompoundTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const CompoundTag*>(&other);
    if (!o || o->tags_.size() != tags_.size()) return false;
    for (const auto& [key, tag] : tags_) {
        const auto it = o->tags_.find(key);
        if (it == o->tags_.end()) return false;
        if (!tag || !it->second) {
            if (tag != it->second) return false;
            continue;
        }
        if (!tag->equals(*it->second)) return false;
    }
    return true;
}

std::shared_ptr<Tag> CompoundTag::put(const std::string& key,
                                      std::shared_ptr<Tag> tag) {
    auto prev = tags_[key];
    tags_[key] = std::move(tag);
    return prev;
}

void CompoundTag::putByte(const std::string& key, std::int8_t value) {
    put(key, ByteTag::of(value));
}
void CompoundTag::putShort(const std::string& key, std::int16_t value) {
    put(key, ShortTag::of(value));
}
void CompoundTag::putInt(const std::string& key, std::int32_t value) {
    put(key, IntTag::of(value));
}
void CompoundTag::putLong(const std::string& key, std::int64_t value) {
    put(key, LongTag::of(value));
}
void CompoundTag::putUuid(const std::string& key, const Uuid& value) {
    // Java NbtHelper.fromUuid → IntArrayTag of 4 ints.
    const std::int64_t most = value.first;
    const std::int64_t least = value.second;
    put(key, IntArrayTag::of(std::vector<std::int32_t>{
        static_cast<std::int32_t>(most >> 32),
        static_cast<std::int32_t>(most),
        static_cast<std::int32_t>(least >> 32),
        static_cast<std::int32_t>(least)}));
}
void CompoundTag::putFloat(const std::string& key, float value) {
    put(key, FloatTag::of(value));
}
void CompoundTag::putDouble(const std::string& key, double value) {
    put(key, DoubleTag::of(value));
}
void CompoundTag::putString(const std::string& key, const std::string& value) {
    put(key, StringTag::of(value));
}
void CompoundTag::putByteArray(const std::string& key,
                               const std::vector<std::int8_t>& value) {
    put(key, ByteArrayTag::of(value));
}
void CompoundTag::putIntArray(const std::string& key,
                              const std::vector<std::int32_t>& value) {
    put(key, IntArrayTag::of(value));
}
void CompoundTag::putLongArray(const std::string& key,
                               const std::vector<std::int64_t>& value) {
    put(key, LongArrayTag::of(value));
}
void CompoundTag::putBoolean(const std::string& key, bool value) {
    put(key, ByteTag::of(value));
}
void CompoundTag::putCompound(const std::string& key,
                              std::shared_ptr<CompoundTag> tag) {
    put(key, std::move(tag));
}
void CompoundTag::putList(const std::string& key,
                          std::shared_ptr<ListTag> tag) {
    put(key, std::move(tag));
}

namespace {

const AbstractNumberTag* asNumber(const Tag* tag) {
    return dynamic_cast<const AbstractNumberTag*>(tag);
}

} // namespace

std::int8_t CompoundTag::getByte(const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* n = asNumber(tag.get())) return n->getByte();
    return 0;
}
std::int16_t CompoundTag::getShort(const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* n = asNumber(tag.get())) return n->getShort();
    return 0;
}
std::int32_t CompoundTag::getInt(const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* n = asNumber(tag.get())) return n->getInt();
    return 0;
}
std::int64_t CompoundTag::getLong(const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* n = asNumber(tag.get())) return n->getLong();
    return 0;
}

CompoundTag::Uuid CompoundTag::getUuid(const std::string& key) const {
    // Java NbtHelper.toUuid: IntArrayTag[4] → two longs.
    const auto values = getIntArray(key);
    if (values.size() != 4) return {0, 0};
    const std::int64_t most =
        (static_cast<std::int64_t>(values[0]) << 32) |
        (static_cast<std::int64_t>(values[1]) & 0xFFFFFFFFLL);
    const std::int64_t least =
        (static_cast<std::int64_t>(values[2]) << 32) |
        (static_cast<std::int64_t>(values[3]) & 0xFFFFFFFFLL);
    return {most, least};
}

float CompoundTag::getFloat(const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* n = asNumber(tag.get())) return n->getFloat();
    return 0.0f;
}
double CompoundTag::getDouble(const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* n = asNumber(tag.get())) return n->getDouble();
    return 0.0;
}

std::string CompoundTag::getString(const std::string& key) const {
    const auto& tag = get(key);
    if (!tag) return "";
    if (tag->getType() == 8) return tag->asString();
    return tag->toString();
}

std::vector<std::int8_t> CompoundTag::getByteArray(
    const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* a = dynamic_cast<const ByteArrayTag*>(tag.get())) {
        return a->getValue();
    }
    return {};
}
std::vector<std::int32_t> CompoundTag::getIntArray(
    const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* a = dynamic_cast<const IntArrayTag*>(tag.get())) {
        return a->getValue();
    }
    return {};
}
std::vector<std::int64_t> CompoundTag::getLongArray(
    const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* a = dynamic_cast<const LongArrayTag*>(tag.get())) {
        return a->getValue();
    }
    return {};
}

bool CompoundTag::getBoolean(const std::string& key) const {
    return getByte(key) != 0;
}

std::shared_ptr<CompoundTag> CompoundTag::getCompound(
    const std::string& key) const {
    const auto& tag = get(key);
    if (const auto* c = dynamic_cast<const CompoundTag*>(tag.get())) {
        return std::dynamic_pointer_cast<CompoundTag>(tag);
    }
    return std::make_shared<CompoundTag>();
}

std::shared_ptr<ListTag> CompoundTag::getList(
    const std::string& key, int elementType) const {
    // Java getList(key, type): returns the live list when empty or the
    // element type matches; a fresh empty list otherwise.
    const auto& tag = get(key);
    if (tag && tag->getType() == 9) {
        const auto list = std::dynamic_pointer_cast<ListTag>(tag);
        if (list->isEmpty() || list->getElementType() == elementType) {
            return list;
        }
    }
    return std::make_shared<ListTag>();
}

std::shared_ptr<Tag> CompoundTag::get(const std::string& key) const {
    const auto it = tags_.find(key);
    return it != tags_.end() ? it->second : nullptr;
}

bool CompoundTag::contains(const std::string& key) const {
    return tags_.find(key) != tags_.end();
}

bool CompoundTag::contains(const std::string& key, int type) const {
    const int tagType = getType(key);
    if (tagType == type) return true;
    return type == 99 && tagType >= 1 && tagType <= 6;
}

bool CompoundTag::containsUuid(const std::string& key) const {
    // Java: IntArrayTag reader with 4 elements.
    const auto& tag = get(key);
    if (const auto* a = dynamic_cast<const IntArrayTag*>(tag.get())) {
        return a->getValue().size() == 4;
    }
    return false;
}

int CompoundTag::getType(const std::string& key) const {
    const auto& tag = get(key);
    return tag ? tag->getType() : 0;
}

void CompoundTag::remove(const std::string& key) { tags_.erase(key); }

std::vector<std::string> CompoundTag::getKeys() const {
    std::vector<std::string> keys;
    keys.reserve(tags_.size());
    for (const auto& [key, tag] : tags_) keys.push_back(key);
    return keys;
}

CompoundTag& CompoundTag::copyFrom(const CompoundTag& source) {
    for (const auto& [key, tag] : source.tags_) {
        if (tag && tag->getType() == 10) {
            if (contains(key, 10)) {
                getCompound(key)->copyFrom(
                    *dynamic_cast<const CompoundTag*>(tag.get()));
                continue;
            }
            put(key, tag->copy());
            continue;
        }
        put(key, tag ? tag->copy() : nullptr);
    }
    return *this;
}

std::string CompoundTag::escapeTagKey(const std::string& key) {
    // Java PATTERN [A-Za-z0-9._+-]+ stays bare, else StringTag.escape.
    if (std::regex_match(key, keyPattern())) return key;
    return StringTag::escape(key);
}

} // namespace nbt
