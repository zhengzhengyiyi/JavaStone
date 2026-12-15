#include "nbt/ArrayTags.h"
#include "nbt/DataStreams.h"
#include "nbt/PositionTracker.h"
#include "nbt/Tags.h"
#include <stdexcept>

namespace nbt {

// --- ByteArrayTag ------------------------------------------------------------

ByteArrayTag::ByteArrayTag(std::vector<std::int8_t> value)
    : value_(std::move(value)) {}

std::shared_ptr<ByteArrayTag> ByteArrayTag::of(std::vector<std::int8_t> value) {
    return std::make_shared<ByteArrayTag>(std::move(value));
}

void ByteArrayTag::write(DataOutput& output) const {
    output.writeInt(static_cast<std::int32_t>(value_.size()));
    for (std::int8_t v : value_) output.writeByte(v);
}

std::shared_ptr<Tag> ByteArrayTag::copy() const {
    return std::make_shared<ByteArrayTag>(value_);
}

const TagReader& ByteArrayTag::getReader() const { return TagReaders::of(7); }

std::string ByteArrayTag::toString() const {
    std::string out = "[B;";
    for (std::size_t i = 0; i < value_.size(); ++i) {
        if (i) out += ',';
        out += std::to_string(value_[i]) + "b";
    }
    return out + ']';
}

bool ByteArrayTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const ByteArrayTag*>(&other);
    return o && o->value_ == value_;
}

// --- IntArrayTag -------------------------------------------------------------

IntArrayTag::IntArrayTag(std::vector<std::int32_t> value)
    : value_(std::move(value)) {}

std::shared_ptr<IntArrayTag> IntArrayTag::of(std::vector<std::int32_t> value) {
    return std::make_shared<IntArrayTag>(std::move(value));
}

void IntArrayTag::write(DataOutput& output) const {
    output.writeInt(static_cast<std::int32_t>(value_.size()));
    for (std::int32_t v : value_) output.writeInt(v);
}

std::shared_ptr<Tag> IntArrayTag::copy() const {
    return std::make_shared<IntArrayTag>(value_);
}

const TagReader& IntArrayTag::getReader() const { return TagReaders::of(11); }

std::string IntArrayTag::toString() const {
    std::string out = "[I;";
    for (std::size_t i = 0; i < value_.size(); ++i) {
        if (i) out += ',';
        out += std::to_string(value_[i]);
    }
    return out + ']';
}

bool IntArrayTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const IntArrayTag*>(&other);
    return o && o->value_ == value_;
}

// --- LongArrayTag ------------------------------------------------------------

LongArrayTag::LongArrayTag(std::vector<std::int64_t> value)
    : value_(std::move(value)) {}

std::shared_ptr<LongArrayTag> LongArrayTag::of(std::vector<std::int64_t> value) {
    return std::make_shared<LongArrayTag>(std::move(value));
}

void LongArrayTag::write(DataOutput& output) const {
    output.writeInt(static_cast<std::int32_t>(value_.size()));
    for (std::int64_t v : value_) output.writeLong(v);
}

std::shared_ptr<Tag> LongArrayTag::copy() const {
    return std::make_shared<LongArrayTag>(value_);
}

const TagReader& LongArrayTag::getReader() const { return TagReaders::of(12); }

std::string LongArrayTag::toString() const {
    std::string out = "[L;";
    for (std::size_t i = 0; i < value_.size(); ++i) {
        if (i) out += ',';
        out += std::to_string(value_[i]) + "L";
    }
    return out + ']';
}

bool LongArrayTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const LongArrayTag*>(&other);
    return o && o->value_ == value_;
}

} // namespace nbt
