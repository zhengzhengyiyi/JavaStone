#pragma once

#include "nbt/Tag.h"
#include <cstdint>
#include <vector>

namespace nbt {

class DataOutput;
class DataInput;
class PositionTracker;

/** Java net.minecraft.nbt.ByteArrayTag. */
class ByteArrayTag : public Tag {
public:
    explicit ByteArrayTag(std::vector<std::int8_t> value = {});
    static std::shared_ptr<ByteArrayTag> of(std::vector<std::int8_t> value);

    const std::vector<std::int8_t>& getValue() const { return value_; }
    std::vector<std::int8_t>& getValue() { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 7; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

private:
    std::vector<std::int8_t> value_;
};

/** Java net.minecraft.nbt.IntArrayTag. */
class IntArrayTag : public Tag {
public:
    explicit IntArrayTag(std::vector<std::int32_t> value = {});
    static std::shared_ptr<IntArrayTag> of(std::vector<std::int32_t> value);

    const std::vector<std::int32_t>& getValue() const { return value_; }
    std::vector<std::int32_t>& getValue() { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 11; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

private:
    std::vector<std::int32_t> value_;
};

/** Java net.minecraft.nbt.LongArrayTag. */
class LongArrayTag : public Tag {
public:
    explicit LongArrayTag(std::vector<std::int64_t> value = {});
    static std::shared_ptr<LongArrayTag> of(std::vector<std::int64_t> value);

    const std::vector<std::int64_t>& getValue() const { return value_; }
    std::vector<std::int64_t>& getValue() { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 12; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

private:
    std::vector<std::int64_t> value_;
};

} // namespace nbt
