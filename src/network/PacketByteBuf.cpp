#include "network/PacketByteBuf.h"

#include <stdexcept>
#include <iostream>

namespace network {

PacketByteBuf::PacketByteBuf() {
    data_.reserve(256);
}

PacketByteBuf::PacketByteBuf(const std::vector<std::uint8_t>& data)
    : data_(data), readerIndex_(0), writerIndex_(data.size()) {
}

PacketByteBuf::PacketByteBuf(std::vector<std::uint8_t>&& data)
    : data_(std::move(data)), readerIndex_(0), writerIndex_(data_.size()) {
}

void PacketByteBuf::writeByte(std::int8_t value) {
    ensureWritable(1);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value);
}

void PacketByteBuf::writeUnsignedByte(std::uint8_t value) {
    ensureWritable(1);
    data_[writerIndex_++] = value;
}

void PacketByteBuf::writeShort(std::int16_t value) {
    ensureWritable(2);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 8);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value);
}

void PacketByteBuf::writeUnsignedShort(std::uint16_t value) {
    ensureWritable(2);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 8);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value);
}

void PacketByteBuf::writeInt(std::int32_t value) {
    ensureWritable(4);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 24);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 16);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 8);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value);
}

void PacketByteBuf::writeLong(std::int64_t value) {
    ensureWritable(8);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 56);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 48);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 40);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 32);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 24);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 16);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value >> 8);
    data_[writerIndex_++] = static_cast<std::uint8_t>(value);
}

void PacketByteBuf::writeFloat(float value) {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(float));
    writeInt(static_cast<std::int32_t>(bits));
}

void PacketByteBuf::writeDouble(double value) {
    std::uint64_t bits;
    std::memcpy(&bits, &value, sizeof(double));
    writeLong(static_cast<std::int64_t>(bits));
}

void PacketByteBuf::writeBoolean(bool value) {
    writeUnsignedByte(value ? 1 : 0);
}

void PacketByteBuf::writeString(const std::string& value) {
    writeString(value, 32767);
}

void PacketByteBuf::writeString(const std::string& value, std::size_t maxLength) {
    if (value.size() > maxLength) {
        throw std::runtime_error("String too long");
    }
    writeVarInt(static_cast<std::int32_t>(value.size()));
    writeBytes(reinterpret_cast<const std::uint8_t*>(value.data()), value.size());
}

void PacketByteBuf::writeBytes(const std::uint8_t* data, std::size_t length) {
    ensureWritable(length);
    std::memcpy(data_.data() + writerIndex_, data, length);
    writerIndex_ += length;
}

std::int8_t PacketByteBuf::readByte() {
    if (readerIndex_ + 1 > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    return static_cast<std::int8_t>(data_[readerIndex_++]);
}

std::uint8_t PacketByteBuf::readUnsignedByte() {
    if (readerIndex_ + 1 > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    return data_[readerIndex_++];
}

std::int16_t PacketByteBuf::readShort() {
    if (readerIndex_ + 2 > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    std::int16_t value = (static_cast<std::int16_t>(data_[readerIndex_]) << 8) |
                        static_cast<std::int16_t>(data_[readerIndex_ + 1]);
    readerIndex_ += 2;
    return value;
}

std::uint16_t PacketByteBuf::readUnsignedShort() {
    if (readerIndex_ + 2 > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    std::uint16_t value = (static_cast<std::uint16_t>(data_[readerIndex_]) << 8) |
                         static_cast<std::uint16_t>(data_[readerIndex_ + 1]);
    readerIndex_ += 2;
    return value;
}

std::int32_t PacketByteBuf::readInt() {
    if (readerIndex_ + 4 > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    std::int32_t value = (static_cast<std::int32_t>(data_[readerIndex_]) << 24) |
                        (static_cast<std::int32_t>(data_[readerIndex_ + 1]) << 16) |
                        (static_cast<std::int32_t>(data_[readerIndex_ + 2]) << 8) |
                        static_cast<std::int32_t>(data_[readerIndex_ + 3]);
    readerIndex_ += 4;
    return value;
}

std::int64_t PacketByteBuf::readLong() {
    if (readerIndex_ + 8 > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    std::int64_t value = (static_cast<std::int64_t>(data_[readerIndex_]) << 56) |
                        (static_cast<std::int64_t>(data_[readerIndex_ + 1]) << 48) |
                        (static_cast<std::int64_t>(data_[readerIndex_ + 2]) << 40) |
                        (static_cast<std::int64_t>(data_[readerIndex_ + 3]) << 32) |
                        (static_cast<std::int64_t>(data_[readerIndex_ + 4]) << 24) |
                        (static_cast<std::int64_t>(data_[readerIndex_ + 5]) << 16) |
                        (static_cast<std::int64_t>(data_[readerIndex_ + 6]) << 8) |
                        static_cast<std::int64_t>(data_[readerIndex_ + 7]);
    readerIndex_ += 8;
    return value;
}

float PacketByteBuf::readFloat() {
    std::uint32_t bits = static_cast<std::uint32_t>(readInt());
    float value;
    std::memcpy(&value, &bits, sizeof(float));
    return value;
}

double PacketByteBuf::readDouble() {
    std::uint64_t bits = static_cast<std::uint64_t>(readLong());
    double value;
    std::memcpy(&value, &bits, sizeof(double));
    return value;
}

bool PacketByteBuf::readBoolean() {
    return readUnsignedByte() != 0;
}

std::string PacketByteBuf::readString(std::size_t maxLength) {
    std::int32_t length = readVarInt();
    if (length < 0 || static_cast<std::size_t>(length) > maxLength) {
        throw std::runtime_error("Invalid string length");
    }
    if (readerIndex_ + static_cast<std::size_t>(length) > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    std::string value(reinterpret_cast<const char*>(data_.data() + readerIndex_), length);
    readerIndex_ += length;
    return value;
}

void PacketByteBuf::readBytes(std::uint8_t* data, std::size_t length) {
    if (readerIndex_ + length > writerIndex_) {
        throw std::runtime_error("Buffer underflow");
    }
    std::memcpy(data, data_.data() + readerIndex_, length);
    readerIndex_ += length;
}

void PacketByteBuf::clear() {
    readerIndex_ = 0;
    writerIndex_ = 0;
    data_.clear();
}

void PacketByteBuf::ensureWritable(std::size_t length) {
    if (writableBytes() < length) {
        data_.resize(writerIndex_ + length);
    }
}

void PacketByteBuf::writeVarInt(std::int32_t value) {
    // Variable-length integer encoding (VarInt)
    std::uint32_t v = static_cast<std::uint32_t>(value);
    while ((v & 0xFFFFFF80) != 0) {
        writeUnsignedByte(static_cast<std::uint8_t>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    writeUnsignedByte(static_cast<std::uint8_t>(v));
}

std::string PacketByteBuf::readUuidHex() {
    const std::int64_t most = readLong();
    const std::int64_t least = readLong();
    char hex[33];
    std::snprintf(hex, sizeof(hex), "%016llx%016llx",
                  static_cast<unsigned long long>(most),
                  static_cast<unsigned long long>(least));
    return std::string(hex, 32);
}

void PacketByteBuf::writeUuidHex(const std::string& hex) {
    if (hex.size() != 32) throw std::runtime_error("Invalid UUID hex length");
    auto parse = [](const std::string& s, std::size_t offset) -> std::uint64_t {
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < 16; ++i) {
            const char c = s[offset + i];
            const int digit = (c >= '0' && c <= '9') ? c - '0'
                : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (digit < 0) throw std::runtime_error("Invalid UUID hex digit");
            v = (v << 4) | static_cast<std::uint64_t>(digit);
        }
        return v;
    };
    writeLong(static_cast<std::int64_t>(parse(hex, 0)));
    writeLong(static_cast<std::int64_t>(parse(hex, 16)));
}

std::int32_t PacketByteBuf::readVarInt() {
    std::int32_t value = 0;
    int i = 0;
    std::uint8_t b;
    do {
        b = readUnsignedByte();
        value |= (b & 0x7F) << (i * 7);
        i++;
        if (i > 5) {
            throw std::runtime_error("VarInt too big");
        }
    } while ((b & 0x80) != 0);
    return value;
}

}
