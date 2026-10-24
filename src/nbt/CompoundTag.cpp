#include "nbt/CompoundTag.h"

#include <cstring>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace nbt {
namespace {

std::unique_ptr<Tag> readPrimitivePayload(TagType type, std::istream& in) {
    switch (type) {
        case TagType::End:
            return std::make_unique<EndTag>();
        case TagType::Byte: {
            char byte = 0;
            in.read(&byte, 1);
            return std::make_unique<ByteTag>(static_cast<std::int8_t>(byte));
        }
        case TagType::Short:
            return std::make_unique<ShortTag>(static_cast<std::int16_t>(readBe16(in)));
        case TagType::Int:
            return std::make_unique<IntTag>(static_cast<std::int32_t>(readBe32(in)));
        case TagType::Long:
            return std::make_unique<LongTag>(static_cast<std::int64_t>(readBe64(in)));
        case TagType::Float: {
            const std::uint32_t bits = readBe32(in);
            float value = 0.0f;
            std::memcpy(&value, &bits, sizeof(value));
            return std::make_unique<FloatTag>(value);
        }
        case TagType::Double: {
            const std::uint64_t bits = readBe64(in);
            double value = 0.0;
            std::memcpy(&value, &bits, sizeof(value));
            return std::make_unique<DoubleTag>(value);
        }
        case TagType::ByteArray: {
            const std::uint32_t length = readBe32(in);
            std::vector<std::int8_t> values(length);
            for (std::uint32_t i = 0; i < length; ++i) {
                char byte = 0;
                in.read(&byte, 1);
                values[i] = static_cast<std::int8_t>(byte);
            }
            return std::make_unique<ByteArrayTag>(std::move(values));
        }
        case TagType::String:
            return std::make_unique<StringTag>(readModifiedUtf8(in));
        case TagType::IntArray: {
            const std::uint32_t length = readBe32(in);
            std::vector<std::int32_t> values(length);
            for (std::uint32_t i = 0; i < length; ++i) {
                values[i] = static_cast<std::int32_t>(readBe32(in));
            }
            return std::make_unique<IntArrayTag>(std::move(values));
        }
        case TagType::LongArray: {
            const std::uint32_t length = readBe32(in);
            std::vector<std::int64_t> values(length);
            for (std::uint32_t i = 0; i < length; ++i) {
                values[i] = static_cast<std::int64_t>(readBe64(in));
            }
            return std::make_unique<LongArrayTag>(std::move(values));
        }
        default:
            throw std::runtime_error("Unknown NBT tag type");
    }
}

}

void CompoundTag::writePayload(std::ostream& out) const {
    for (const auto& entry : tags_) {
        writeNamedTag(out, entry.first, *entry.second);
    }
    const unsigned char end = 0;
    out.write(reinterpret_cast<const char*>(&end), 1);
}

std::unique_ptr<Tag> CompoundTag::copy() const {
    auto clone = std::make_unique<CompoundTag>();
    for (const auto& entry : tags_) {
        clone->put(entry.first, entry.second->copy());
    }
    return clone;
}

void CompoundTag::put(const std::string& key, std::unique_ptr<Tag> tag) {
    tags_[key] = std::move(tag);
}

void CompoundTag::putByte(const std::string& key, std::int8_t value) {
    put(key, std::make_unique<ByteTag>(value));
}

void CompoundTag::putShort(const std::string& key, std::int16_t value) {
    put(key, std::make_unique<ShortTag>(value));
}

void CompoundTag::putInt(const std::string& key, std::int32_t value) {
    put(key, std::make_unique<IntTag>(value));
}

void CompoundTag::putLong(const std::string& key, std::int64_t value) {
    put(key, std::make_unique<LongTag>(value));
}

void CompoundTag::putFloat(const std::string& key, float value) {
    put(key, std::make_unique<FloatTag>(value));
}

void CompoundTag::putDouble(const std::string& key, double value) {
    put(key, std::make_unique<DoubleTag>(value));
}

void CompoundTag::putString(const std::string& key, const std::string& value) {
    put(key, std::make_unique<StringTag>(value));
}

void CompoundTag::putBoolean(const std::string& key, bool value) {
    putByte(key, value ? 1 : 0);
}

void CompoundTag::putByteArray(const std::string& key, std::vector<std::int8_t> value) {
    put(key, std::make_unique<ByteArrayTag>(std::move(value)));
}

void CompoundTag::putIntArray(const std::string& key, std::vector<std::int32_t> value) {
    put(key, std::make_unique<IntArrayTag>(std::move(value)));
}

void CompoundTag::putLongArray(const std::string& key, std::vector<std::int64_t> value) {
    put(key, std::make_unique<LongArrayTag>(std::move(value)));
}

void CompoundTag::put(const std::string& key, CompoundTag&& compound) {
    put(key, std::make_unique<CompoundTag>(std::move(compound)));
}

void CompoundTag::put(const std::string& key, const CompoundTag& compound) {
    put(key, compound.copy());
}

void CompoundTag::put(const std::string& key, ListTag&& list) {
    put(key, std::make_unique<ListTag>(std::move(list)));
}

bool CompoundTag::contains(const std::string& key) const {
    return tags_.find(key) != tags_.end();
}

bool CompoundTag::contains(const std::string& key, TagType expected) const {
    const auto it = tags_.find(key);
    return it != tags_.end() && it->second->type() == expected;
}

std::string CompoundTag::getString(const std::string& key) const {
    const auto it = tags_.find(key);
    if (it == tags_.end() || it->second->type() != TagType::String) return "";
    return static_cast<const StringTag*>(it->second.get())->value();
}

std::int32_t CompoundTag::getInt(const std::string& key) const {
    const auto it = tags_.find(key);
    if (it == tags_.end()) return 0;
    switch (it->second->type()) {
        case TagType::Byte: return static_cast<const ByteTag*>(it->second.get())->value();
        case TagType::Short: return static_cast<const ShortTag*>(it->second.get())->value();
        case TagType::Int: return static_cast<const IntTag*>(it->second.get())->value();
        case TagType::Long: return static_cast<std::int32_t>(static_cast<const LongTag*>(it->second.get())->value());
        default: return 0;
    }
}

std::int64_t CompoundTag::getLong(const std::string& key) const {
    const auto it = tags_.find(key);
    if (it == tags_.end()) return 0;
    switch (it->second->type()) {
        case TagType::Byte: return static_cast<const ByteTag*>(it->second.get())->value();
        case TagType::Short: return static_cast<const ShortTag*>(it->second.get())->value();
        case TagType::Int: return static_cast<const IntTag*>(it->second.get())->value();
        case TagType::Long: return static_cast<const LongTag*>(it->second.get())->value();
        default: return 0;
    }
}

bool CompoundTag::getBoolean(const std::string& key) const {
    return getInt(key) != 0;
}

const CompoundTag* CompoundTag::getCompound(const std::string& key) const {
    const auto it = tags_.find(key);
    if (it == tags_.end() || it->second->type() != TagType::Compound) return nullptr;
    return static_cast<const CompoundTag*>(it->second.get());
}

void CompoundTag::writeNamedTag(std::ostream& out, const std::string& name, const Tag& tag) {
    const unsigned char type = static_cast<unsigned char>(tag.type());
    out.write(reinterpret_cast<const char*>(&type), 1);
    writeModifiedUtf8(out, name);
    tag.writePayload(out);
}

std::unique_ptr<Tag> CompoundTag::createAndRead(TagType type, std::istream& in, int depth) {
    if (type == TagType::Compound) return readPayload(in, depth);
    if (type == TagType::List) return ListTag::readPayload(in, depth);
    return readPrimitivePayload(type, in);
}

std::unique_ptr<Tag> CompoundTag::readPayload(std::istream& in, int depth) {
    if (depth > 512) throw std::runtime_error("NBT depth too large");
    auto compound = std::make_unique<CompoundTag>();
    while (true) {
        char typeByte = 0;
        in.read(&typeByte, 1);
        if (!in) throw std::runtime_error("Unexpected EOF in CompoundTag");
        const auto type = static_cast<TagType>(static_cast<unsigned char>(typeByte));
        if (type == TagType::End) break;
        const std::string name = readModifiedUtf8(in);
        compound->put(name, createAndRead(type, in, depth + 1));
    }
    return compound;
}

void ListTag::writePayload(std::ostream& out) const {
    const unsigned char type = static_cast<unsigned char>(elementType_);
    out.write(reinterpret_cast<const char*>(&type), 1);
    writeBe32(out, static_cast<std::uint32_t>(values_.size()));
    for (const auto& value : values_) {
        value->writePayload(out);
    }
}

std::unique_ptr<Tag> ListTag::copy() const {
    auto clone = std::make_unique<ListTag>(elementType_);
    for (const auto& value : values_) {
        clone->add(value->copy());
    }
    return clone;
}

void ListTag::add(std::unique_ptr<Tag> tag) {
    if (values_.empty()) elementType_ = tag->type();
    values_.push_back(std::move(tag));
}

void ListTag::add(CompoundTag compound) {
    add(std::make_unique<CompoundTag>(std::move(compound)));
}

std::unique_ptr<Tag> ListTag::readPayload(std::istream& in, int depth) {
    if (depth > 512) throw std::runtime_error("NBT depth too large");
    char typeByte = 0;
    in.read(&typeByte, 1);
    const auto elementType = static_cast<TagType>(static_cast<unsigned char>(typeByte));
    const std::uint32_t size = readBe32(in);
    auto list = std::make_unique<ListTag>(elementType);
    for (std::uint32_t i = 0; i < size; ++i) {
        list->add(CompoundTag::createAndRead(elementType, in, depth + 1));
    }
    return list;
}

} // namespace nbt
