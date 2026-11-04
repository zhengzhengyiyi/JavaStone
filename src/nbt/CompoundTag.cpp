#include "nbt/CompoundTag.h"
#include "nbt/ListTag.h"
#include <utility>

namespace nbt {
namespace {

class NumberTag : public Tag {
public:
    virtual std::int8_t getByte() const = 0;
    virtual std::int16_t getShort() const = 0;
    virtual std::int32_t getInt() const = 0;
    virtual std::int64_t getLong() const = 0;
    virtual float getFloat() const = 0;
    virtual double getDouble() const = 0;
};

template <typename Value, int Type>
class NumericTag final : public NumberTag {
public:
    explicit NumericTag(Value value) : value(value) {}

    int getType() const override { return Type; }
    std::shared_ptr<Tag> copy() const override {
        return std::make_shared<NumericTag<Value, Type>>(value);
    }
    std::int8_t getByte() const override { return static_cast<std::int8_t>(value); }
    std::int16_t getShort() const override { return static_cast<std::int16_t>(value); }
    std::int32_t getInt() const override { return static_cast<std::int32_t>(value); }
    std::int64_t getLong() const override { return static_cast<std::int64_t>(value); }
    float getFloat() const override { return static_cast<float>(value); }
    double getDouble() const override { return static_cast<double>(value); }

private:
    Value value;
};

class StringTag final : public Tag {
public:
    explicit StringTag(std::string value) : value(std::move(value)) {}

    int getType() const override { return 8; }
    std::shared_ptr<Tag> copy() const override {
        return std::make_shared<StringTag>(value);
    }
    const std::string& getValue() const { return value; }

private:
    std::string value;
};

template <typename Value, int Type>
class ArrayTag final : public Tag {
public:
    explicit ArrayTag(std::vector<Value> value) : value(std::move(value)) {}

    int getType() const override { return Type; }
    std::shared_ptr<Tag> copy() const override {
        return std::make_shared<ArrayTag<Value, Type>>(value);
    }
    const std::vector<Value>& getValue() const { return value; }

private:
    std::vector<Value> value;
};

} // namespace

CompoundTag::CompoundTag() = default;

std::shared_ptr<Tag> CompoundTag::copy() const {
    auto copy = std::make_shared<CompoundTag>();
    for (const auto& [key, tag] : tags) {
        copy->put(key, tag ? tag->copy() : nullptr);
    }
    return copy;
}

void CompoundTag::putByte(const std::string& key, std::int8_t value) {
    put(key, std::make_shared<NumericTag<std::int8_t, 1>>(value));
}

void CompoundTag::putShort(const std::string& key, std::int16_t value) {
    put(key, std::make_shared<NumericTag<std::int16_t, 2>>(value));
}

void CompoundTag::putInt(const std::string& key, std::int32_t value) {
    put(key, std::make_shared<NumericTag<std::int32_t, 3>>(value));
}

void CompoundTag::putLong(const std::string& key, std::int64_t value) {
    put(key, std::make_shared<NumericTag<std::int64_t, 4>>(value));
}

void CompoundTag::putUuid(const std::string& key, const Uuid& value) {
    putLong(key + "Most", value.first);
    putLong(key + "Least", value.second);
}

void CompoundTag::putFloat(const std::string& key, float value) {
    put(key, std::make_shared<NumericTag<float, 5>>(value));
}

void CompoundTag::putDouble(const std::string& key, double value) {
    put(key, std::make_shared<NumericTag<double, 6>>(value));
}

void CompoundTag::putString(const std::string& key, const std::string& value) {
    put(key, std::make_shared<StringTag>(value));
}

void CompoundTag::putByteArray(const std::string& key, const std::vector<std::int8_t>& value) {
    put(key, std::make_shared<ArrayTag<std::int8_t, 7>>(value));
}

void CompoundTag::putIntArray(const std::string& key, const std::vector<std::int32_t>& value) {
    put(key, std::make_shared<ArrayTag<std::int32_t, 11>>(value));
}

void CompoundTag::putLongArray(const std::string& key, const std::vector<std::int64_t>& value) {
    put(key, std::make_shared<ArrayTag<std::int64_t, 12>>(value));
}

void CompoundTag::putBoolean(const std::string& key, bool value) {
    putByte(key, value ? 1 : 0);
}

void CompoundTag::put(const std::string& key, std::shared_ptr<Tag> tag) {
    tags[key] = tag;
}

std::int8_t CompoundTag::getByte(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto number = std::dynamic_pointer_cast<NumberTag>(it->second)) {
            return number->getByte();
        }
    }
    return 0;
}

std::int16_t CompoundTag::getShort(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto number = std::dynamic_pointer_cast<NumberTag>(it->second)) {
            return number->getShort();
        }
    }
    return 0;
}

std::int32_t CompoundTag::getInt(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto number = std::dynamic_pointer_cast<NumberTag>(it->second)) {
            return number->getInt();
        }
    }
    return 0;
}

std::int64_t CompoundTag::getLong(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto number = std::dynamic_pointer_cast<NumberTag>(it->second)) {
            return number->getLong();
        }
    }
    return 0;
}

CompoundTag::Uuid CompoundTag::getUuid(const std::string& key) const {
    return {getLong(key + "Most"), getLong(key + "Least")};
}

float CompoundTag::getFloat(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto number = std::dynamic_pointer_cast<NumberTag>(it->second)) {
            return number->getFloat();
        }
    }
    return 0.0f;
}

double CompoundTag::getDouble(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto number = std::dynamic_pointer_cast<NumberTag>(it->second)) {
            return number->getDouble();
        }
    }
    return 0.0;
}

std::string CompoundTag::getString(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto string = std::dynamic_pointer_cast<StringTag>(it->second)) {
            return string->getValue();
        }
    }
    return "";
}

std::vector<std::int8_t> CompoundTag::getByteArray(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto array = std::dynamic_pointer_cast<ArrayTag<std::int8_t, 7>>(it->second)) {
            return array->getValue();
        }
    }
    return {};
}

std::vector<std::int32_t> CompoundTag::getIntArray(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto array = std::dynamic_pointer_cast<ArrayTag<std::int32_t, 11>>(it->second)) {
            return array->getValue();
        }
    }
    return {};
}

std::vector<std::int64_t> CompoundTag::getLongArray(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto array = std::dynamic_pointer_cast<ArrayTag<std::int64_t, 12>>(it->second)) {
            return array->getValue();
        }
    }
    return {};
}

bool CompoundTag::getBoolean(const std::string& key) const {
    return getByte(key) != 0;
}

std::shared_ptr<CompoundTag> CompoundTag::getCompound(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto compound = std::dynamic_pointer_cast<CompoundTag>(it->second)) {
            return compound;
        }
    }
    return std::make_shared<CompoundTag>();
}

std::shared_ptr<ListTag> CompoundTag::getList(const std::string& key, int elementType) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        if (auto list = std::dynamic_pointer_cast<ListTag>(it->second)) {
            if (list->isEmpty() || list->getElementType() == elementType) {
                return list;
            }
        }
    }
    return std::make_shared<ListTag>();
}

std::shared_ptr<Tag> CompoundTag::get(const std::string& key) const {
    auto it = tags.find(key);
    if (it != tags.end()) {
        return it->second;
    }
    return nullptr;
}

bool CompoundTag::contains(const std::string& key) const {
    return tags.find(key) != tags.end();
}

bool CompoundTag::contains(const std::string& key, int type) const {
    const int tagType = getType(key);
    if (tagType == type) {
        return true;
    }
    return type == 99 && tagType >= 1 && tagType <= 6;
}

bool CompoundTag::containsUuid(const std::string& key) const {
    return contains(key + "Most", 99) && contains(key + "Least", 99);
}

int CompoundTag::getType(const std::string& key) const {
    auto it = tags.find(key);
    return it != tags.end() && it->second ? it->second->getType() : 0;
}

void CompoundTag::remove(const std::string& key) {
    tags.erase(key);
}

std::vector<std::string> CompoundTag::getKeys() const {
    std::vector<std::string> keys;
    for (const auto& [key, tag] : tags) {
        keys.push_back(key);
    }
    return keys;
}

} // namespace nbt
