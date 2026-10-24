#include "nbt/NbtIo.h"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

#include <zlib.h>

namespace nbt {
namespace {

std::vector<unsigned char> gzipCompress(const std::string& raw) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        throw std::runtime_error("deflateInit2 failed");
    }

    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(raw.data()));
    stream.avail_in = static_cast<uInt>(raw.size());

    std::vector<unsigned char> output;
    unsigned char buffer[4096];
    int status = Z_OK;
    do {
        stream.next_out = buffer;
        stream.avail_out = sizeof(buffer);
        status = deflate(&stream, Z_FINISH);
        const std::size_t have = sizeof(buffer) - stream.avail_out;
        output.insert(output.end(), buffer, buffer + have);
    } while (status == Z_OK);

    deflateEnd(&stream);
    if (status != Z_STREAM_END) throw std::runtime_error("gzip compress failed");
    return output;
}

std::string gzipDecompress(const std::vector<unsigned char>& compressed) {
    z_stream stream{};
    if (inflateInit2(&stream, 15 + 16) != Z_OK) {
        throw std::runtime_error("inflateInit2 failed");
    }

    stream.next_in = reinterpret_cast<Bytef*>(const_cast<unsigned char*>(compressed.data()));
    stream.avail_in = static_cast<uInt>(compressed.size());

    std::string output;
    unsigned char buffer[4096];
    int status = Z_OK;
    do {
        stream.next_out = buffer;
        stream.avail_out = sizeof(buffer);
        status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END) {
            inflateEnd(&stream);
            throw std::runtime_error("gzip decompress failed");
        }
        const std::size_t have = sizeof(buffer) - stream.avail_out;
        output.append(reinterpret_cast<char*>(buffer), have);
    } while (status != Z_STREAM_END);

    inflateEnd(&stream);
    return output;
}

}

void NbtIo::write(const CompoundTag& tag, std::ostream& out) {
    const unsigned char type = static_cast<unsigned char>(TagType::Compound);
    out.write(reinterpret_cast<const char*>(&type), 1);
    writeModifiedUtf8(out, "");
    tag.writePayload(out);
}

CompoundTag NbtIo::read(std::istream& in) {
    char typeByte = 0;
    in.read(&typeByte, 1);
    if (static_cast<TagType>(static_cast<unsigned char>(typeByte)) != TagType::Compound) {
        throw std::runtime_error("Root tag must be a named compound tag");
    }
    readModifiedUtf8(in);
    auto tag = CompoundTag::readPayload(in, 0);
    return std::move(*static_cast<CompoundTag*>(tag.get()));
}

void NbtIo::writeCompressed(const CompoundTag& tag, std::ostream& out) {
    std::ostringstream raw;
    write(tag, raw);
    const auto compressed = gzipCompress(raw.str());
    out.write(reinterpret_cast<const char*>(compressed.data()), static_cast<std::streamsize>(compressed.size()));
    if (!out) throw std::runtime_error("Failed writing compressed NBT");
}

CompoundTag NbtIo::readCompressed(std::istream& in) {
    std::vector<unsigned char> compressed((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string raw = gzipDecompress(compressed);
    std::istringstream stream(raw);
    return read(stream);
}

void NbtIo::writeCompressed(const CompoundTag& tag, const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Failed to open " + path.string());
    writeCompressed(tag, out);
}

CompoundTag NbtIo::readCompressed(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Failed to open " + path.string());
    return readCompressed(in);
}

} // namespace nbt
