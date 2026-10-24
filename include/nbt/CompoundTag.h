#pragma once

#include "nbt/Tag.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nbt {

class ListTag;

class CompoundTag final : public Tag {
public:
    TagType type() const override { return TagType::Compound; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override;

    void put(const std::string& key, std::unique_ptr<Tag> tag);
    void putByte(const std::string& key, std::int8_t value);
    void putShort(const std::string& key, std::int16_t value);
    void putInt(const std::string& key, std::int32_t value);
    void putLong(const std::string& key, std::int64_t value);
    void putFloat(const std::string& key, float value);
    void putDouble(const std::string& key, double value);
    void putString(const std::string& key, const std::string& value);
    void putBoolean(const std::string& key, bool value);
    void putByteArray(const std::string& key, std::vector<std::int8_t> value);
    void putIntArray(const std::string& key, std::vector<std::int32_t> value);
    void putLongArray(const std::string& key, std::vector<std::int64_t> value);
    void put(const std::string& key, CompoundTag&& compound);
    void put(const std::string& key, const CompoundTag& compound);
    void put(const std::string& key, ListTag&& list);

    bool contains(const std::string& key) const;
    bool contains(const std::string& key, TagType expected) const;

    std::string getString(const std::string& key) const;
    std::int32_t getInt(const std::string& key) const;
    std::int64_t getLong(const std::string& key) const;
    bool getBoolean(const std::string& key) const;
    const CompoundTag* getCompound(const std::string& key) const;

    const std::map<std::string, std::unique_ptr<Tag>>& entries() const { return tags_; }

    static std::unique_ptr<Tag> readPayload(std::istream& in, int depth);
    static void writeNamedTag(std::ostream& out, const std::string& name, const Tag& tag);
    static std::unique_ptr<Tag> createAndRead(TagType type, std::istream& in, int depth);

private:
    std::map<std::string, std::unique_ptr<Tag>> tags_;
};

class ListTag final : public Tag {
public:
    explicit ListTag(TagType elementType = TagType::End) : elementType_(elementType) {}

    TagType type() const override { return TagType::List; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override;

    void add(std::unique_ptr<Tag> tag);
    void add(CompoundTag compound);
    TagType elementType() const { return elementType_; }
    const std::vector<std::unique_ptr<Tag>>& values() const { return values_; }

    static std::unique_ptr<Tag> readPayload(std::istream& in, int depth);

private:
    TagType elementType_;
    std::vector<std::unique_ptr<Tag>> values_;
};

} // namespace nbt
