#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nbt {

/**
 * Big-endian binary streams matching java.io.DataInput/DataOutput, plus
 * the modified UTF-8 writeUTF/readUTF used by the NBT format.
 */
class DataOutput {
public:
    void writeByte(std::int8_t value);
    void writeShort(std::int16_t value);
    void writeInt(std::int32_t value);
    void writeLong(std::int64_t value);
    void writeFloat(float value);
    void writeDouble(double value);
    void writeBytes(const std::uint8_t* data, std::size_t size);
    /** Java DataOutput.writeUTF: modified UTF-8 with u16 length prefix. */
    void writeUTF(const std::string& value);

    const std::vector<std::uint8_t>& bytes() const { return bytes_; }
    std::vector<std::uint8_t> takeBytes() { return std::move(bytes_); }

private:
    std::vector<std::uint8_t> bytes_;
};

class DataInput {
public:
    explicit DataInput(std::vector<std::uint8_t> bytes)
        : bytes_(std::move(bytes)) {}

    bool hasRemaining() const { return pos_ < bytes_.size(); }
    std::size_t remaining() const { return bytes_.size() - pos_; }

    std::int8_t readByte();
    std::int16_t readShort();
    std::int32_t readInt();
    std::int64_t readLong();
    float readFloat();
    double readDouble();
    std::vector<std::uint8_t> readBytes(std::size_t size);
    /** Java DataInput.readUTF: modified UTF-8 with u16 length prefix. */
    std::string readUTF();

private:
    std::vector<std::uint8_t> bytes_;
    std::size_t pos_ = 0;
};

} // namespace nbt
