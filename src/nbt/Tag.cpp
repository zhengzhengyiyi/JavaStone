#include "nbt/Tag.h"

#include <cstring>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace nbt {
namespace {

void writeBytes(std::ostream& out, const void* data, std::size_t size) {
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    if (!out) throw std::runtime_error("Failed writing NBT data");
}

void readBytes(std::istream& in, void* data, std::size_t size) {
    in.read(reinterpret_cast<char*>(data), static_cast<std::streamsize>(size));
    if (!in) throw std::runtime_error("Failed reading NBT data");
}

}

void writeBe16(std::ostream& out, std::uint16_t value) {
    const unsigned char bytes[2] = {
        static_cast<unsigned char>((value >> 8) & 0xFF),
        static_cast<unsigned char>(value & 0xFF)
    };
    writeBytes(out, bytes, 2);
}

void writeBe32(std::ostream& out, std::uint32_t value) {
    const unsigned char bytes[4] = {
        static_cast<unsigned char>((value >> 24) & 0xFF),
        static_cast<unsigned char>((value >> 16) & 0xFF),
        static_cast<unsigned char>((value >> 8) & 0xFF),
        static_cast<unsigned char>(value & 0xFF)
    };
    writeBytes(out, bytes, 4);
}

void writeBe64(std::ostream& out, std::uint64_t value) {
    const unsigned char bytes[8] = {
        static_cast<unsigned char>((value >> 56) & 0xFF),
        static_cast<unsigned char>((value >> 48) & 0xFF),
        static_cast<unsigned char>((value >> 40) & 0xFF),
        static_cast<unsigned char>((value >> 32) & 0xFF),
        static_cast<unsigned char>((value >> 24) & 0xFF),
        static_cast<unsigned char>((value >> 16) & 0xFF),
        static_cast<unsigned char>((value >> 8) & 0xFF),
        static_cast<unsigned char>(value & 0xFF)
    };
    writeBytes(out, bytes, 8);
}

std::uint16_t readBe16(std::istream& in) {
    unsigned char bytes[2];
    readBytes(in, bytes, 2);
    return static_cast<std::uint16_t>((bytes[0] << 8) | bytes[1]);
}

std::uint32_t readBe32(std::istream& in) {
    unsigned char bytes[4];
    readBytes(in, bytes, 4);
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) |
           static_cast<std::uint32_t>(bytes[3]);
}

std::uint64_t readBe64(std::istream& in) {
    unsigned char bytes[8];
    readBytes(in, bytes, 8);
    return (static_cast<std::uint64_t>(bytes[0]) << 56) |
           (static_cast<std::uint64_t>(bytes[1]) << 48) |
           (static_cast<std::uint64_t>(bytes[2]) << 40) |
           (static_cast<std::uint64_t>(bytes[3]) << 32) |
           (static_cast<std::uint64_t>(bytes[4]) << 24) |
           (static_cast<std::uint64_t>(bytes[5]) << 16) |
           (static_cast<std::uint64_t>(bytes[6]) << 8) |
           static_cast<std::uint64_t>(bytes[7]);
}

void writeModifiedUtf8(std::ostream& out, const std::string& value) {
    writeBe16(out, static_cast<std::uint16_t>(value.size()));
    writeBytes(out, value.data(), value.size());
}

std::string readModifiedUtf8(std::istream& in) {
    const std::uint16_t length = readBe16(in);
    std::string value(length, '\0');
    if (length > 0) readBytes(in, value.data(), length);
    return value;
}

void ByteTag::writePayload(std::ostream& out) const {
    const unsigned char byte = static_cast<unsigned char>(value_);
    writeBytes(out, &byte, 1);
}

void ShortTag::writePayload(std::ostream& out) const {
    writeBe16(out, static_cast<std::uint16_t>(value_));
}

void IntTag::writePayload(std::ostream& out) const {
    writeBe32(out, static_cast<std::uint32_t>(value_));
}

void LongTag::writePayload(std::ostream& out) const {
    writeBe64(out, static_cast<std::uint64_t>(value_));
}

void FloatTag::writePayload(std::ostream& out) const {
    std::uint32_t bits = 0;
    static_assert(sizeof(float) == 4, "float must be 4 bytes");
    std::memcpy(&bits, &value_, sizeof(bits));
    writeBe32(out, bits);
}

void DoubleTag::writePayload(std::ostream& out) const {
    std::uint64_t bits = 0;
    static_assert(sizeof(double) == 8, "double must be 8 bytes");
    std::memcpy(&bits, &value_, sizeof(bits));
    writeBe64(out, bits);
}

void StringTag::writePayload(std::ostream& out) const {
    writeModifiedUtf8(out, value_);
}

void ByteArrayTag::writePayload(std::ostream& out) const {
    writeBe32(out, static_cast<std::uint32_t>(value_.size()));
    for (std::int8_t byte : value_) {
        const unsigned char raw = static_cast<unsigned char>(byte);
        writeBytes(out, &raw, 1);
    }
}

void IntArrayTag::writePayload(std::ostream& out) const {
    writeBe32(out, static_cast<std::uint32_t>(value_.size()));
    for (std::int32_t item : value_) {
        writeBe32(out, static_cast<std::uint32_t>(item));
    }
}

void LongArrayTag::writePayload(std::ostream& out) const {
    writeBe32(out, static_cast<std::uint32_t>(value_.size()));
    for (std::int64_t item : value_) {
        writeBe64(out, static_cast<std::uint64_t>(item));
    }
}

} // namespace nbt
