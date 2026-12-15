#include "nbt/DataStreams.h"
#include <cstring>
#include <stdexcept>

namespace nbt {
namespace {

void append16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v));
}

void append32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    append16(out, static_cast<std::uint16_t>(v >> 16));
    append16(out, static_cast<std::uint16_t>(v));
}

void append64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    append32(out, static_cast<std::uint32_t>(v >> 32));
    append32(out, static_cast<std::uint32_t>(v));
}

std::uint16_t read16(const std::vector<std::uint8_t>& b, std::size_t& p) {
    std::uint16_t v = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(b[p]) << 8) | b[p + 1]);
    p += 2;
    return v;
}

std::uint32_t read32(const std::vector<std::uint8_t>& b, std::size_t& p) {
    std::uint32_t hi = read16(b, p);
    std::uint32_t lo = read16(b, p);
    return (hi << 16) | lo;
}

std::uint64_t read64(const std::vector<std::uint8_t>& b, std::size_t& p) {
    std::uint64_t hi = read32(b, p);
    std::uint64_t lo = read32(b, p);
    return (hi << 32) | lo;
}

[[noreturn]] void eof() { throw std::runtime_error("Unexpected end of NBT data"); }

void need(const std::vector<std::uint8_t>& b, std::size_t pos, std::size_t n) {
    if (pos + n > b.size()) eof();
}

/** Decode UTF-8 to UTF-16 code units (surrogate pairs kept separate). */
std::vector<std::uint16_t> utf8ToUtf16(const std::string& utf8) {
    std::vector<std::uint16_t> out;
    for (std::size_t i = 0; i < utf8.size();) {
        const std::uint8_t c = static_cast<std::uint8_t>(utf8[i]);
        std::uint32_t cp;
        std::size_t len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
        else { cp = c & 0x07; len = 4; }
        if (i + len > utf8.size()) break;
        for (std::size_t j = 1; j < len; ++j)
            cp = (cp << 6) | (static_cast<std::uint8_t>(utf8[i + j]) & 0x3F);
        i += len;
        if (cp < 0x10000) {
            out.push_back(static_cast<std::uint16_t>(cp));
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<std::uint16_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<std::uint16_t>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

/** Java DataOutputStream.writeUTF modified-UTF-8 encoding of one unit. */
void writeMutf8Unit(std::vector<std::uint8_t>& out, std::uint16_t unit) {
    if (unit == 0) {
        out.push_back(0xC0); out.push_back(0x80);
    } else if (unit < 0x80) {
        out.push_back(static_cast<std::uint8_t>(unit));
    } else if (unit < 0x800) {
        out.push_back(static_cast<std::uint8_t>(0xC0 | (unit >> 6)));
        out.push_back(static_cast<std::uint8_t>(0x80 | (unit & 0x3F)));
    } else {
        out.push_back(static_cast<std::uint8_t>(0xE0 | (unit >> 12)));
        out.push_back(static_cast<std::uint8_t>(0x80 | ((unit >> 6) & 0x3F)));
        out.push_back(static_cast<std::uint8_t>(0x80 | (unit & 0x3F)));
    }
}

/** Append one UTF-16 code point (possibly supplementary) as UTF-8. */
void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

/** Java DataInputStream.readUTF modified-UTF-8 decode. */
std::string readMutf8(const std::vector<std::uint8_t>& b, std::size_t& p,
                      std::uint16_t byteLen) {
    const std::size_t end = p + byteLen;
    if (end > b.size()) eof();
    std::string out;
    std::uint32_t pendingHigh = 0;
    while (p < end) {
        const std::uint8_t c = b[p++];
        std::uint32_t unit;
        if (c >> 7 == 0) {
            unit = c;
        } else if ((c & 0xE0) == 0xC0) {
            need(b, p, 1);
            unit = ((c & 0x1F) << 6) | (b[p++] & 0x3F);
        } else if ((c & 0xF0) == 0xE0) {
            need(b, p, 2);
            unit = ((c & 0x0F) << 12) | ((b[p] & 0x3F) << 6) |
                   (b[p + 1] & 0x3F);
            p += 2;
        } else {
            throw std::runtime_error("Invalid modified UTF-8 in NBT string");
        }
        // MUTF-8 encodes NUL as C0 80.
        if (unit == 0 && c == 0xC0) unit = 0;
        if (unit >= 0xD800 && unit <= 0xDBFF) {
            pendingHigh = unit;
            continue;
        }
        if (unit >= 0xDC00 && unit <= 0xDFFF && pendingHigh) {
            const std::uint32_t cp = 0x10000 +
                ((pendingHigh - 0xD800) << 10) + (unit - 0xDC00);
            pendingHigh = 0;
            appendUtf8(out, cp);
        } else {
            pendingHigh = 0;
            appendUtf8(out, unit);
        }
    }
    if (p != end) eof();
    return out;
}

} // namespace

void DataOutput::writeByte(std::int8_t value) {
    bytes_.push_back(static_cast<std::uint8_t>(value));
}

void DataOutput::writeShort(std::int16_t value) {
    append16(bytes_, static_cast<std::uint16_t>(value));
}

void DataOutput::writeInt(std::int32_t value) {
    append32(bytes_, static_cast<std::uint32_t>(value));
}

void DataOutput::writeLong(std::int64_t value) {
    append64(bytes_, static_cast<std::uint64_t>(value));
}

void DataOutput::writeFloat(float value) {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    append32(bytes_, bits);
}

void DataOutput::writeDouble(double value) {
    std::uint64_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    append64(bytes_, bits);
}

void DataOutput::writeBytes(const std::uint8_t* data, std::size_t size) {
    bytes_.insert(bytes_.end(), data, data + size);
}

void DataOutput::writeUTF(const std::string& value) {
    std::vector<std::uint16_t> units = utf8ToUtf16(value);
    if (units.size() > 0xFFFF) {
        throw std::runtime_error("UTF string too large for NBT writeUTF");
    }
    append16(bytes_, static_cast<std::uint16_t>(units.size()));
    for (std::uint16_t unit : units) writeMutf8Unit(bytes_, unit);
}

std::int8_t DataInput::readByte() {
    need(bytes_, pos_, 1);
    return static_cast<std::int8_t>(bytes_[pos_++]);
}

std::int16_t DataInput::readShort() {
    need(bytes_, pos_, 2);
    return static_cast<std::int16_t>(read16(bytes_, pos_));
}

std::int32_t DataInput::readInt() {
    need(bytes_, pos_, 4);
    return static_cast<std::int32_t>(read32(bytes_, pos_));
}

std::int64_t DataInput::readLong() {
    need(bytes_, pos_, 8);
    return static_cast<std::int64_t>(read64(bytes_, pos_));
}

float DataInput::readFloat() {
    need(bytes_, pos_, 4);
    const std::uint32_t bits = read32(bytes_, pos_);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

double DataInput::readDouble() {
    need(bytes_, pos_, 8);
    const std::uint64_t bits = read64(bytes_, pos_);
    double value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::vector<std::uint8_t> DataInput::readBytes(std::size_t size) {
    need(bytes_, pos_, size);
    std::vector<std::uint8_t> out(bytes_.begin() + pos_,
                                   bytes_.begin() + pos_ + size);
    pos_ += size;
    return out;
}

std::string DataInput::readUTF() {
    need(bytes_, pos_, 2);
    const std::uint16_t len = read16(bytes_, pos_);
    return readMutf8(bytes_, pos_, len);
}

} // namespace nbt
