#pragma once

#include <cstdint>
#include <istream>
#include <memory>
#include <ostream>
#include <string>
#include <vector>

namespace nbt {

enum class TagType : std::uint8_t {
    End = 0,
    Byte = 1,
    Short = 2,
    Int = 3,
    Long = 4,
    Float = 5,
    Double = 6,
    ByteArray = 7,
    String = 8,
    List = 9,
    Compound = 10,
    IntArray = 11,
    LongArray = 12
};

class Tag {
public:
    virtual ~Tag() = default;
    virtual TagType type() const = 0;
    virtual void writePayload(std::ostream& out) const = 0;
    virtual std::unique_ptr<Tag> copy() const = 0;
};

class EndTag final : public Tag {
public:
    TagType type() const override { return TagType::End; }
    void writePayload(std::ostream&) const override {}
    std::unique_ptr<Tag> copy() const override { return std::make_unique<EndTag>(); }
};

class ByteTag final : public Tag {
public:
    explicit ByteTag(std::int8_t value) : value_(value) {}
    TagType type() const override { return TagType::Byte; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<ByteTag>(value_); }
    std::int8_t value() const { return value_; }

private:
    std::int8_t value_;
};

class ShortTag final : public Tag {
public:
    explicit ShortTag(std::int16_t value) : value_(value) {}
    TagType type() const override { return TagType::Short; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<ShortTag>(value_); }
    std::int16_t value() const { return value_; }

private:
    std::int16_t value_;
};

class IntTag final : public Tag {
public:
    explicit IntTag(std::int32_t value) : value_(value) {}
    TagType type() const override { return TagType::Int; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<IntTag>(value_); }
    std::int32_t value() const { return value_; }

private:
    std::int32_t value_;
};

class LongTag final : public Tag {
public:
    explicit LongTag(std::int64_t value) : value_(value) {}
    TagType type() const override { return TagType::Long; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<LongTag>(value_); }
    std::int64_t value() const { return value_; }

private:
    std::int64_t value_;
};

class FloatTag final : public Tag {
public:
    explicit FloatTag(float value) : value_(value) {}
    TagType type() const override { return TagType::Float; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<FloatTag>(value_); }
    float value() const { return value_; }

private:
    float value_;
};

class DoubleTag final : public Tag {
public:
    explicit DoubleTag(double value) : value_(value) {}
    TagType type() const override { return TagType::Double; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<DoubleTag>(value_); }
    double value() const { return value_; }

private:
    double value_;
};

class StringTag final : public Tag {
public:
    explicit StringTag(std::string value) : value_(std::move(value)) {}
    TagType type() const override { return TagType::String; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<StringTag>(value_); }
    const std::string& value() const { return value_; }

private:
    std::string value_;
};

class ByteArrayTag final : public Tag {
public:
    explicit ByteArrayTag(std::vector<std::int8_t> value) : value_(std::move(value)) {}
    TagType type() const override { return TagType::ByteArray; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<ByteArrayTag>(value_); }
    const std::vector<std::int8_t>& value() const { return value_; }

private:
    std::vector<std::int8_t> value_;
};

class IntArrayTag final : public Tag {
public:
    explicit IntArrayTag(std::vector<std::int32_t> value) : value_(std::move(value)) {}
    TagType type() const override { return TagType::IntArray; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<IntArrayTag>(value_); }
    const std::vector<std::int32_t>& value() const { return value_; }

private:
    std::vector<std::int32_t> value_;
};

class LongArrayTag final : public Tag {
public:
    explicit LongArrayTag(std::vector<std::int64_t> value) : value_(std::move(value)) {}
    TagType type() const override { return TagType::LongArray; }
    void writePayload(std::ostream& out) const override;
    std::unique_ptr<Tag> copy() const override { return std::make_unique<LongArrayTag>(value_); }
    const std::vector<std::int64_t>& value() const { return value_; }

private:
    std::vector<std::int64_t> value_;
};

void writeModifiedUtf8(std::ostream& out, const std::string& value);
void writeBe16(std::ostream& out, std::uint16_t value);
void writeBe32(std::ostream& out, std::uint32_t value);
void writeBe64(std::ostream& out, std::uint64_t value);
std::string readModifiedUtf8(std::istream& in);
std::uint16_t readBe16(std::istream& in);
std::uint32_t readBe32(std::istream& in);
std::uint64_t readBe64(std::istream& in);

} // namespace nbt
