#include "nbt/NbtIo.h"
#include "nbt/DataStreams.h"
#include "nbt/PositionTracker.h"
#include "nbt/Tags.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <zlib.h>

namespace nbt {
namespace {

/** Java NbtIo.read(DataInput, tracker): type byte + UTF name + payload. */
std::shared_ptr<Tag> readTag(DataInput& input, int depth,
                             PositionTracker& tracker) {
    const std::int8_t type = input.readByte();
    if (type == 0) {
        return std::shared_ptr<Tag>(
            const_cast<EndTag*>(&EndTag::instance()), [](Tag*) {});
    }
    input.readUTF();  // root/entry name — payload follows regardless
    const TagReader& reader = TagReaders::of(type);
    return reader.read(input, depth, tracker);
}

/** Java NbtIo.write(Tag, DataOutput). */
void writeTag(const Tag& tag, DataOutput& output) {
    output.writeByte(static_cast<std::int8_t>(tag.getType()));
    if (tag.getType() == 0) return;
    output.writeUTF("");
    tag.write(output);
}

std::vector<std::uint8_t> readFileBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Could not open NBT file: " +
                                        path.string());
    return std::vector<std::uint8_t>(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>());
}

std::vector<std::uint8_t> gunzip(const std::vector<std::uint8_t>& compressed) {
    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
        throw std::runtime_error("Failed to initialize zlib inflate");
    }
    stream.next_in = const_cast<Bytef*>(compressed.data());
    stream.avail_in = static_cast<uInt>(compressed.size());
    std::vector<std::uint8_t> out;
    std::uint8_t buffer[32768];
    int result = Z_OK;
    while (result == Z_OK) {
        stream.next_out = buffer;
        stream.avail_out = sizeof(buffer);
        result = inflate(&stream, Z_NO_FLUSH);
        if (result != Z_OK && result != Z_STREAM_END) {
            inflateEnd(&stream);
            throw std::runtime_error("Failed to decompress NBT data");
        }
        out.insert(out.end(), buffer,
                   buffer + (sizeof(buffer) - stream.avail_out));
    }
    inflateEnd(&stream);
    return out;
}

std::vector<std::uint8_t> gzip(const std::vector<std::uint8_t>& data) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED,
                     16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        throw std::runtime_error("Failed to initialize zlib deflate");
    }
    stream.next_in = const_cast<Bytef*>(data.data());
    stream.avail_in = static_cast<uInt>(data.size());
    std::vector<std::uint8_t> out;
    std::uint8_t buffer[32768];
    int result = Z_OK;
    while (result == Z_OK) {
        stream.next_out = buffer;
        stream.avail_out = sizeof(buffer);
        result = deflate(&stream, Z_FINISH);
        if (result != Z_OK && result != Z_STREAM_END) {
            deflateEnd(&stream);
            throw std::runtime_error("Failed to compress NBT data");
        }
        out.insert(out.end(), buffer,
                   buffer + (sizeof(buffer) - stream.avail_out));
    }
    deflateEnd(&stream);
    return out;
}

} // namespace

std::shared_ptr<CompoundTag> NbtIo::read(const std::filesystem::path& path) {
    // Java NbtIo.read(File): null when the file does not exist.
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return nullptr;
    auto bytes = readFileBytes(path);
    DataInput input(std::move(bytes));
    auto tracker = PositionTracker::unlimited();
    auto tag = readTag(input, 0, tracker);
    auto compound = std::dynamic_pointer_cast<CompoundTag>(tag);
    if (!compound) {
        throw std::runtime_error(
            "Root tag must be a named compound tag");
    }
    return compound;
}

std::shared_ptr<CompoundTag> NbtIo::readCompressed(
    const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return nullptr;
    auto bytes = gunzip(readFileBytes(path));
    DataInput input(std::move(bytes));
    auto tracker = PositionTracker::unlimited();
    auto tag = readTag(input, 0, tracker);
    auto compound = std::dynamic_pointer_cast<CompoundTag>(tag);
    if (!compound) {
        throw std::runtime_error(
            "Root tag must be a named compound tag");
    }
    return compound;
}

void NbtIo::write(const std::filesystem::path& path,
                  std::shared_ptr<CompoundTag> tag) {
    DataOutput output;
    writeTag(*tag, output);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        throw std::runtime_error("Could not open NBT file for writing: " +
                                 path.string());
    }
    const auto& bytes = output.bytes();
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
}

void NbtIo::writeCompressed(const std::filesystem::path& path,
                            std::shared_ptr<CompoundTag> tag) {
    DataOutput output;
    writeTag(*tag, output);
    const auto compressed = gzip(output.bytes());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        throw std::runtime_error("Could not open NBT file for writing: " +
                                 path.string());
    }
    file.write(reinterpret_cast<const char*>(compressed.data()),
               static_cast<std::streamsize>(compressed.size()));
}

} // namespace nbt
