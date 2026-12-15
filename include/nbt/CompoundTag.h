#pragma once

#include "nbt/Tag.h"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nbt {

class ListTag;

/**
 * Java net.minecraft.nbt.CompoundTag: ordered map of named tags.
 * getX() follow Java semantics — numeric getters accept any
 * AbstractNumberTag, getString falls back to toString() for non-strings.
 */
class CompoundTag : public Tag {
public:
    /** Java UUID storage: IntArrayTag of 4 ints (NbtHelper.fromUuid). */
    using Uuid = std::pair<std::int64_t, std::int64_t>;

    CompoundTag();
    ~CompoundTag() override = default;

    std::uint8_t getType() const override { return 10; }
    void write(class DataOutput& output) const override;
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    // Put methods — put() returns the previous tag like Java Map.put.
    std::shared_ptr<Tag> put(const std::string& key, std::shared_ptr<Tag> tag);
    void putByte(const std::string& key, std::int8_t value);
    void putShort(const std::string& key, std::int16_t value);
    void putInt(const std::string& key, std::int32_t value);
    void putLong(const std::string& key, std::int64_t value);
    void putUuid(const std::string& key, const Uuid& value);
    void putFloat(const std::string& key, float value);
    void putDouble(const std::string& key, double value);
    void putString(const std::string& key, const std::string& value);
    void putByteArray(const std::string& key, const std::vector<std::int8_t>& value);
    void putIntArray(const std::string& key, const std::vector<std::int32_t>& value);
    void putLongArray(const std::string& key, const std::vector<std::int64_t>& value);
    void putBoolean(const std::string& key, bool value);
    void putCompound(const std::string& key, std::shared_ptr<CompoundTag> tag);
    void putList(const std::string& key, std::shared_ptr<ListTag> tag);

    // Get methods (Java defaults: 0 / "" / empty on missing or wrong type).
    std::int8_t getByte(const std::string& key) const;
    std::int16_t getShort(const std::string& key) const;
    std::int32_t getInt(const std::string& key) const;
    std::int64_t getLong(const std::string& key) const;
    Uuid getUuid(const std::string& key) const;
    float getFloat(const std::string& key) const;
    double getDouble(const std::string& key) const;
    /** Java getString: asString() for StringTag, toString() otherwise. */
    std::string getString(const std::string& key) const;
    std::vector<std::int8_t> getByteArray(const std::string& key) const;
    std::vector<std::int32_t> getIntArray(const std::string& key) const;
    std::vector<std::int64_t> getLongArray(const std::string& key) const;
    bool getBoolean(const std::string& key) const;
    std::shared_ptr<CompoundTag> getCompound(const std::string& key) const;
    std::shared_ptr<ListTag> getList(const std::string& key, int elementType) const;
    std::shared_ptr<Tag> get(const std::string& key) const;

    // Utility methods
    bool contains(const std::string& key) const;
    /** Java contains(key, type); type 99 = any numeric (1-6). */
    bool contains(const std::string& key, int type) const;
    bool containsUuid(const std::string& key) const;
    int getType(const std::string& key) const;
    void remove(const std::string& key);
    int getSize() const { return static_cast<int>(tags_.size()); }
    bool isEmpty() const { return tags_.empty(); }
    std::vector<std::string> getKeys() const;

    /** Java CompoundTag.copyFrom: recursive merge of source into this. */
    CompoundTag& copyFrom(const CompoundTag& source);

    /** Java CompoundTag.escapeTagKey: [A-Za-z0-9._+-]+ stays bare. */
    static std::string escapeTagKey(const std::string& key);

private:
    std::map<std::string, std::shared_ptr<Tag>> tags_;
};

} // namespace nbt
