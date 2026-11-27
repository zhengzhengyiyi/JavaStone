#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <cstring>

namespace network {

/**
 * A buffer for reading and writing packet data.
 * Mirrors net.minecraft.util.PacketByteBuf
 */
class PacketByteBuf {
public:
    PacketByteBuf();
    explicit PacketByteBuf(const std::vector<std::uint8_t>& data);
    explicit PacketByteBuf(std::vector<std::uint8_t>&& data);

    // Write operations
    void writeByte(std::int8_t value);
    void writeUnsignedByte(std::uint8_t value);
    void writeShort(std::int16_t value);
    void writeUnsignedShort(std::uint16_t value);
    void writeInt(std::int32_t value);
    void writeLong(std::int64_t value);
    void writeFloat(float value);
    void writeDouble(double value);
    void writeBoolean(bool value);
    void writeString(const std::string& value);
    void writeString(const std::string& value, std::size_t maxLength);
    void writeBytes(const std::uint8_t* data, std::size_t length);
    void writeVarInt(std::int32_t value);

    // Read operations
    std::int8_t readByte();
    std::uint8_t readUnsignedByte();
    std::int16_t readShort();
    std::uint16_t readUnsignedShort();
    std::int32_t readInt();
    std::int64_t readLong();
    float readFloat();
    double readDouble();
    bool readBoolean();
    std::string readString(std::size_t maxLength = 32767);
    void readBytes(std::uint8_t* data, std::size_t length);
    std::int32_t readVarInt();
    // Java UUID wire format: two big-endian longs -> 32-char hex (no dashes).
    std::string readUuidHex();
    void writeUuidHex(const std::string& hex);

    // Utility
    const std::vector<std::uint8_t>& getData() const { return data_; }
    std::vector<std::uint8_t>& getData() { return data_; }
    std::size_t readerIndex() const { return readerIndex_; }
    void readerIndex(std::size_t index) { readerIndex_ = index; }
    std::size_t writerIndex() const { return writerIndex_; }
    std::size_t readableBytes() const { return writerIndex_ - readerIndex_; }
    std::size_t writableBytes() const { return data_.size() - writerIndex_; }

    void clear();
    void ensureWritable(std::size_t length);

private:
    std::vector<std::uint8_t> data_;
    std::size_t readerIndex_ = 0;
    std::size_t writerIndex_ = 0;
};

}
