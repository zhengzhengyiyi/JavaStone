#pragma once

#include "nbt/Tag.h"
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <string>
#include <vector>

namespace nbt {

class ListTag;

class CompoundTag : public Tag {
public:
    using Uuid = std::pair<std::int64_t, std::int64_t>;

    CompoundTag();
    ~CompoundTag() override = default;

    int getType() const override { return 10; }
    std::shared_ptr<Tag> copy() const override;

    // Put methods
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
    void put(const std::string& key, std::shared_ptr<Tag> tag);

    // Get methods
    std::int8_t getByte(const std::string& key) const;
    std::int16_t getShort(const std::string& key) const;
    std::int32_t getInt(const std::string& key) const;
    std::int64_t getLong(const std::string& key) const;
    Uuid getUuid(const std::string& key) const;
    float getFloat(const std::string& key) const;
    double getDouble(const std::string& key) const;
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
    bool contains(const std::string& key, int type) const;
    bool containsUuid(const std::string& key) const;
    int getType(const std::string& key) const;
    void remove(const std::string& key);
    int getSize() const { return tags.size(); }
    bool isEmpty() const { return tags.empty(); }
    std::vector<std::string> getKeys() const;

private:
    std::map<std::string, std::shared_ptr<Tag>> tags;
};

} // namespace nbt
