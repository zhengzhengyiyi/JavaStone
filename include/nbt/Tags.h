#pragma once

#include "nbt/Tag.h"
#include <cstdint>
#include <string>

namespace nbt {

class DataOutput;
class DataInput;
class PositionTracker;

/** Java net.minecraft.nbt.EndTag — singleton, type 0. */
class EndTag : public Tag {
public:
    static const EndTag& instance();

    std::uint8_t getType() const override { return 0; }
    void write(DataOutput&) const override {}
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string asString() const override { return "END"; }
    std::string toString() const override { return "END"; }
    bool equals(const Tag& other) const override;
};

/** Java net.minecraft.nbt.AbstractNumberTag. */
class AbstractNumberTag : public Tag {
public:
    virtual std::int64_t getLong() const = 0;
    virtual std::int32_t getInt() const = 0;
    virtual std::int16_t getShort() const = 0;
    virtual std::int8_t getByte() const = 0;
    virtual double getDouble() const = 0;
    virtual float getFloat() const = 0;
};

/** Java net.minecraft.nbt.ByteTag. */
class ByteTag : public AbstractNumberTag {
public:
    explicit ByteTag(std::int8_t value);
    static std::shared_ptr<ByteTag> of(std::int8_t value);
    static std::shared_ptr<ByteTag> of(bool value);
    static const std::shared_ptr<ByteTag>& zero();
    static const std::shared_ptr<ByteTag>& one();

    std::int8_t getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 1; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    std::int64_t getLong() const override { return value_; }
    std::int32_t getInt() const override { return value_; }
    std::int16_t getShort() const override { return value_; }
    std::int8_t getByte() const override { return value_; }
    double getDouble() const override { return value_; }
    float getFloat() const override { return value_; }

private:
    std::int8_t value_;
};

/** Java net.minecraft.nbt.ShortTag. */
class ShortTag : public AbstractNumberTag {
public:
    explicit ShortTag(std::int16_t value);
    static std::shared_ptr<ShortTag> of(std::int16_t value);

    std::int16_t getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 2; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    std::int64_t getLong() const override { return value_; }
    std::int32_t getInt() const override { return value_; }
    std::int16_t getShort() const override { return value_; }
    std::int8_t getByte() const override { return static_cast<std::int8_t>(value_); }
    double getDouble() const override { return value_; }
    float getFloat() const override { return value_; }

private:
    std::int16_t value_;
};

/** Java net.minecraft.nbt.IntTag. */
class IntTag : public AbstractNumberTag {
public:
    explicit IntTag(std::int32_t value);
    static std::shared_ptr<IntTag> of(std::int32_t value);

    std::int32_t getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 3; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    std::int64_t getLong() const override { return value_; }
    std::int32_t getInt() const override { return value_; }
    std::int16_t getShort() const override { return static_cast<std::int16_t>(value_); }
    std::int8_t getByte() const override { return static_cast<std::int8_t>(value_); }
    double getDouble() const override { return value_; }
    float getFloat() const override { return value_; }

private:
    std::int32_t value_;
};

/** Java net.minecraft.nbt.LongTag. */
class LongTag : public AbstractNumberTag {
public:
    explicit LongTag(std::int64_t value);
    static std::shared_ptr<LongTag> of(std::int64_t value);

    std::int64_t getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 4; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    std::int64_t getLong() const override { return value_; }
    std::int32_t getInt() const override { return static_cast<std::int32_t>(value_); }
    std::int16_t getShort() const override { return static_cast<std::int16_t>(value_); }
    std::int8_t getByte() const override { return static_cast<std::int8_t>(value_); }
    double getDouble() const override { return value_; }
    float getFloat() const override { return value_; }

private:
    std::int64_t value_;
};

/** Java net.minecraft.nbt.FloatTag. */
class FloatTag : public AbstractNumberTag {
public:
    explicit FloatTag(float value);
    static std::shared_ptr<FloatTag> of(float value);

    float getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 5; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    std::int64_t getLong() const override { return value_; }
    std::int32_t getInt() const override { return value_; }
    std::int16_t getShort() const override { return value_; }
    std::int8_t getByte() const override { return value_; }
    double getDouble() const override { return value_; }
    float getFloat() const override { return value_; }

private:
    float value_;
};

/** Java net.minecraft.nbt.DoubleTag. */
class DoubleTag : public AbstractNumberTag {
public:
    explicit DoubleTag(double value);
    static std::shared_ptr<DoubleTag> of(double value);

    double getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 6; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    std::int64_t getLong() const override { return value_; }
    std::int32_t getInt() const override { return value_; }
    std::int16_t getShort() const override { return value_; }
    std::int8_t getByte() const override { return value_; }
    double getDouble() const override { return value_; }
    float getFloat() const override { return value_; }

private:
    double value_;
};

/** Java net.minecraft.nbt.StringTag. */
class StringTag : public Tag {
public:
    explicit StringTag(std::string value);
    static std::shared_ptr<StringTag> of(const std::string& value);
    static std::shared_ptr<StringTag> of(std::string&& value);

    /** Java StringTag.escape: quote-wrap with opposite-quote escaping. */
    static std::string escape(const std::string& value);

    const std::string& getValue() const { return value_; }

    void write(DataOutput& output) const override;
    std::uint8_t getType() const override { return 8; }
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string asString() const override { return value_; }
    std::string toString() const override;
    bool equals(const Tag& other) const override;

private:
    std::string value_;
};

} // namespace nbt
