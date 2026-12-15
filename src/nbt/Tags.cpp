#include "nbt/Tags.h"
#include "nbt/ArrayTags.h"
#include "nbt/DataStreams.h"
#include "nbt/ListTag.h"
#include "nbt/CompoundTag.h"
#include "nbt/PositionTracker.h"
#include "TagReaderFns.h"
#include <charconv>
#include <cmath>
#include <cstring>
#include <system_error>

namespace nbt {
namespace {

/** Java Double.toString/Float.toString shortest form + Java spelling. */
std::string javaNumber(double value, bool isFloat) {
    if (std::isnan(value)) return "NaN";
    if (std::isinf(value)) return value < 0 ? "-Infinity" : "Infinity";
    char buf[64];
    auto result = std::to_chars(buf, buf + sizeof(buf), value,
                                std::chars_format::general);
    std::string out(buf, result.ptr);
    // Java always renders a decimal point or exponent for float/double.
    if (out.find_first_of(".eEnN") == std::string::npos) out += ".0";
    // Java uses 'E' uppercase in exponents.
    for (char& c : out) if (c == 'e') c = 'E';
    // Java drops the '+' in exponents? No — keeps it. Trim leading zeros in
    // exponent like Java does (1.0E7 not 1.0E+07? Java: "1.0E7").
    const auto epos = out.find('E');
    if (epos != std::string::npos) {
        std::string mant = out.substr(0, epos);
        std::string exp = out.substr(epos + 1);
        bool neg = !exp.empty() && exp[0] == '-';
        if (!neg && !exp.empty() && exp[0] == '+') exp.erase(exp.begin());
        else if (exp.empty() || exp[0] == '-') {
            if (!exp.empty() && exp[0] == '+') exp.erase(exp.begin());
        }
        while (exp.size() > 1 && exp[0] == '0') exp.erase(exp.begin());
        out = mant + "E" + (neg ? "-" : "") + exp;
    }
    (void)isFloat;
    return out;
}

} // namespace

namespace detail {

// --- TagReaders (Java XxxTag.READER) -------------------------------------

std::shared_ptr<Tag> readEndTag(DataInput&, int, PositionTracker&) {
    return std::shared_ptr<Tag>(const_cast<EndTag*>(&EndTag::instance()),
                                [](Tag*) {});
}

std::shared_ptr<Tag> readByteTag(DataInput& in, int, PositionTracker& t) {
    t.add(72);
    return ByteTag::of(in.readByte());
}

std::shared_ptr<Tag> readShortTag(DataInput& in, int, PositionTracker& t) {
    t.add(80);
    return ShortTag::of(in.readShort());
}

std::shared_ptr<Tag> readIntTag(DataInput& in, int, PositionTracker& t) {
    t.add(96);
    return IntTag::of(in.readInt());
}

std::shared_ptr<Tag> readLongTag(DataInput& in, int, PositionTracker& t) {
    t.add(128);
    return LongTag::of(in.readLong());
}

std::shared_ptr<Tag> readFloatTag(DataInput& in, int, PositionTracker& t) {
    t.add(96);
    return FloatTag::of(in.readFloat());
}

std::shared_ptr<Tag> readDoubleTag(DataInput& in, int, PositionTracker& t) {
    t.add(128);
    return DoubleTag::of(in.readDouble());
}

std::shared_ptr<Tag> readByteArrayTag(DataInput& in, int, PositionTracker& t) {
    t.add(192);
    const std::int32_t size = in.readInt();
    if (size < 0) throw std::runtime_error("Invalid byte array length: " +
                                           std::to_string(size));
    t.add(8 * static_cast<std::int64_t>(size));
    auto bytes = in.readBytes(static_cast<std::size_t>(size));
    std::vector<std::int8_t> values;
    values.reserve(bytes.size());
    for (std::uint8_t b : bytes) values.push_back(static_cast<std::int8_t>(b));
    return ByteArrayTag::of(std::move(values));
}

std::shared_ptr<Tag> readStringTag(DataInput& in, int, PositionTracker& t) {
    t.add(288);
    const std::string value = in.readUTF();
    t.add(16 * static_cast<std::int64_t>(value.size()));
    return StringTag::of(value);
}

std::shared_ptr<Tag> readIntArrayTag(DataInput& in, int, PositionTracker& t) {
    t.add(192);
    const std::int32_t size = in.readInt();
    if (size < 0) throw std::runtime_error("Invalid int array length: " +
                                           std::to_string(size));
    t.add(32 * static_cast<std::int64_t>(size));
    std::vector<std::int32_t> values;
    values.reserve(static_cast<std::size_t>(size));
    for (std::int32_t i = 0; i < size; ++i) values.push_back(in.readInt());
    return IntArrayTag::of(std::move(values));
}

std::shared_ptr<Tag> readLongArrayTag(DataInput& in, int, PositionTracker& t) {
    t.add(192);
    const std::int32_t size = in.readInt();
    if (size < 0) throw std::runtime_error("Invalid long array length: " +
                                           std::to_string(size));
    t.add(64 * static_cast<std::int64_t>(size));
    std::vector<std::int64_t> values;
    values.reserve(static_cast<std::size_t>(size));
    for (std::int32_t i = 0; i < size; ++i) values.push_back(in.readLong());
    return LongArrayTag::of(std::move(values));
}

} // namespace detail

// --- EndTag ---------------------------------------------------------------

const EndTag& EndTag::instance() {
    static const EndTag instance;
    return instance;
}

std::shared_ptr<Tag> EndTag::copy() const {
    return std::shared_ptr<Tag>(const_cast<EndTag*>(this), [](Tag*) {});
}

const TagReader& EndTag::getReader() const { return TagReaders::of(0); }

bool EndTag::equals(const Tag& other) const { return other.getType() == 0; }

// --- ByteTag ----------------------------------------------------------------

ByteTag::ByteTag(std::int8_t value) : value_(value) {}

std::shared_ptr<ByteTag> ByteTag::of(std::int8_t value) {
    return std::make_shared<ByteTag>(value);
}

std::shared_ptr<ByteTag> ByteTag::of(bool value) {
    return of(value ? static_cast<std::int8_t>(1)
                    : static_cast<std::int8_t>(0));
}

const std::shared_ptr<ByteTag>& ByteTag::zero() {
    static const auto tag = std::make_shared<ByteTag>(0);
    return tag;
}

const std::shared_ptr<ByteTag>& ByteTag::one() {
    static const auto tag = std::make_shared<ByteTag>(1);
    return tag;
}

void ByteTag::write(DataOutput& output) const { output.writeByte(value_); }
std::shared_ptr<Tag> ByteTag::copy() const {
    return std::make_shared<ByteTag>(value_);
}
const TagReader& ByteTag::getReader() const { return TagReaders::of(1); }
std::string ByteTag::toString() const {
    return std::to_string(value_) + "b";
}
bool ByteTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const ByteTag*>(&other);
    return o && o->value_ == value_;
}

// --- ShortTag ---------------------------------------------------------------

ShortTag::ShortTag(std::int16_t value) : value_(value) {}
std::shared_ptr<ShortTag> ShortTag::of(std::int16_t value) {
    return std::make_shared<ShortTag>(value);
}
void ShortTag::write(DataOutput& output) const {
    output.writeShort(value_);
}
std::shared_ptr<Tag> ShortTag::copy() const {
    return std::make_shared<ShortTag>(value_);
}
const TagReader& ShortTag::getReader() const { return TagReaders::of(2); }
std::string ShortTag::toString() const {
    return std::to_string(value_) + "s";
}
bool ShortTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const ShortTag*>(&other);
    return o && o->value_ == value_;
}

// --- IntTag -----------------------------------------------------------------

IntTag::IntTag(std::int32_t value) : value_(value) {}
std::shared_ptr<IntTag> IntTag::of(std::int32_t value) {
    return std::make_shared<IntTag>(value);
}
void IntTag::write(DataOutput& output) const { output.writeInt(value_); }
std::shared_ptr<Tag> IntTag::copy() const {
    return std::make_shared<IntTag>(value_);
}
const TagReader& IntTag::getReader() const { return TagReaders::of(3); }
std::string IntTag::toString() const { return std::to_string(value_); }
bool IntTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const IntTag*>(&other);
    return o && o->value_ == value_;
}

// --- LongTag ----------------------------------------------------------------

LongTag::LongTag(std::int64_t value) : value_(value) {}
std::shared_ptr<LongTag> LongTag::of(std::int64_t value) {
    return std::make_shared<LongTag>(value);
}
void LongTag::write(DataOutput& output) const { output.writeLong(value_); }
std::shared_ptr<Tag> LongTag::copy() const {
    return std::make_shared<LongTag>(value_);
}
const TagReader& LongTag::getReader() const { return TagReaders::of(4); }
std::string LongTag::toString() const {
    return std::to_string(value_) + "L";
}
bool LongTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const LongTag*>(&other);
    return o && o->value_ == value_;
}

// --- FloatTag / DoubleTag ---------------------------------------------------

FloatTag::FloatTag(float value) : value_(value) {}
std::shared_ptr<FloatTag> FloatTag::of(float value) {
    return std::make_shared<FloatTag>(value);
}
void FloatTag::write(DataOutput& output) const {
    output.writeFloat(value_);
}
std::shared_ptr<Tag> FloatTag::copy() const {
    return std::make_shared<FloatTag>(value_);
}
const TagReader& FloatTag::getReader() const { return TagReaders::of(5); }
std::string FloatTag::toString() const {
    return javaNumber(value_, true) + "f";
}
bool FloatTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const FloatTag*>(&other);
    return o && o->value_ == value_;
}

DoubleTag::DoubleTag(double value) : value_(value) {}
std::shared_ptr<DoubleTag> DoubleTag::of(double value) {
    return std::make_shared<DoubleTag>(value);
}
void DoubleTag::write(DataOutput& output) const {
    output.writeDouble(value_);
}
std::shared_ptr<Tag> DoubleTag::copy() const {
    return std::make_shared<DoubleTag>(value_);
}
const TagReader& DoubleTag::getReader() const { return TagReaders::of(6); }
std::string DoubleTag::toString() const {
    return javaNumber(value_, false) + "d";
}
bool DoubleTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const DoubleTag*>(&other);
    return o && o->value_ == value_;
}

// --- StringTag ---------------------------------------------------------------

StringTag::StringTag(std::string value) : value_(std::move(value)) {}
std::shared_ptr<StringTag> StringTag::of(const std::string& value) {
    return std::make_shared<StringTag>(value);
}
std::shared_ptr<StringTag> StringTag::of(std::string&& value) {
    return std::make_shared<StringTag>(std::move(value));
}

std::string StringTag::escape(const std::string& value) {
    // Java StringTag.escape: the first quote char encountered selects the
    // opposite quote as the wrapper; backslashes and the wrapper quote are
    // escaped.
    char quote = 0;
    for (char c : value) {
        if (c == '"' || c == '\'') {
            quote = (c == '"') ? '\'' : '"';
            break;
        }
    }
    if (quote == 0) quote = '"';
    std::string out;
    out.push_back(quote);
    for (char c : value) {
        if (c == '\\' || c == quote) out.push_back('\\');
        out.push_back(c);
    }
    out.push_back(quote);
    return out;
}

void StringTag::write(DataOutput& output) const {
    output.writeUTF(value_);
}
std::shared_ptr<Tag> StringTag::copy() const {
    return std::make_shared<StringTag>(value_);
}
const TagReader& StringTag::getReader() const { return TagReaders::of(8); }
std::string StringTag::toString() const { return escape(value_); }
bool StringTag::equals(const Tag& other) const {
    const auto* o = dynamic_cast<const StringTag*>(&other);
    return o && o->value_ == value_;
}

std::string Tag::asString() const { return toString(); }

} // namespace nbt
