#include "world/storage/RegionFile.h"
#include "nbt/NbtIo.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <zlib.h>

namespace world {
namespace storage {
namespace {

constexpr int kSectorSize = 4096;
const unsigned char kEmptySector[kSectorSize] = {};

std::vector<unsigned char> zlibCompress(const std::string& raw) {
    z_stream stream{};
    if (deflateInit(&stream, Z_DEFAULT_COMPRESSION) != Z_OK) {
        throw std::runtime_error("deflateInit failed");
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
        output.insert(output.end(), buffer, buffer + (sizeof(buffer) - stream.avail_out));
    } while (status == Z_OK);
    deflateEnd(&stream);
    if (status != Z_STREAM_END) throw std::runtime_error("zlib compress failed");
    return output;
}

void writeBe32ToFile(std::fstream& file, std::uint32_t value) {
    const unsigned char bytes[4] = {
        static_cast<unsigned char>((value >> 24) & 0xFF),
        static_cast<unsigned char>((value >> 16) & 0xFF),
        static_cast<unsigned char>((value >> 8) & 0xFF),
        static_cast<unsigned char>(value & 0xFF)
    };
    file.write(reinterpret_cast<const char*>(bytes), 4);
}

std::uint32_t readBe32FromFile(std::fstream& file) {
    unsigned char bytes[4];
    file.read(reinterpret_cast<char*>(bytes), 4);
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) |
           static_cast<std::uint32_t>(bytes[3]);
}

}

RegionFile::RegionFile(const std::filesystem::path& path) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }

    const bool exists = std::filesystem::exists(path, ec);
    file_.open(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file_ && !exists) {
        std::ofstream create(path, std::ios::binary);
        create.write(reinterpret_cast<const char*>(kEmptySector), kSectorSize);
        create.write(reinterpret_cast<const char*>(kEmptySector), kSectorSize);
        create.close();
        file_.open(path, std::ios::in | std::ios::out | std::ios::binary);
    }
    if (!file_) throw std::runtime_error("Failed to open region file: " + path.string());

    file_.seekg(0, std::ios::end);
    std::streamoff length = file_.tellg();
    if (length < 2 * kSectorSize) {
        file_.seekp(0);
        file_.write(reinterpret_cast<const char*>(kEmptySector), kSectorSize);
        file_.write(reinterpret_cast<const char*>(kEmptySector), kSectorSize);
        length = 2 * kSectorSize;
    }

    const int sectorCount = static_cast<int>(length / kSectorSize);
    sectorFree_.assign(sectorCount, true);
    if (sectorFree_.size() >= 2) {
        sectorFree_[0] = false;
        sectorFree_[1] = false;
    }

    file_.seekg(0);
    for (int i = 0; i < 1024; ++i) {
        offsets_[i] = static_cast<int>(readBe32FromFile(file_));
        const int offset = offsets_[i];
        if (offset == 0) continue;
        const int start = offset >> 8;
        const int size = offset & 0xFF;
        for (int s = 0; s < size && start + s < static_cast<int>(sectorFree_.size()); ++s) {
            sectorFree_[start + s] = false;
        }
    }
    for (int i = 0; i < 1024; ++i) {
        chunkTimestamps_[i] = static_cast<int>(readBe32FromFile(file_));
    }
}

RegionFile::~RegionFile() {
    if (file_.is_open()) file_.close();
}

void RegionFile::write(const util::math::ChunkPos& chunkPos, const nbt::CompoundTag& tag) {
    std::ostringstream raw;
    nbt::NbtIo::write(tag, raw);
    write(chunkPos, zlibCompress(raw.str()));
}

void RegionFile::write(const util::math::ChunkPos& chunkPos, const std::vector<unsigned char>& compressed) {
    const int payloadSize = static_cast<int>(compressed.size());
    const int sectorsNeeded = (payloadSize + 5) / kSectorSize + 1;
    if (sectorsNeeded >= 256) throw std::runtime_error("Chunk too large to save");

    int existing = getSectorData(chunkPos);
    int startSector = existing >> 8;
    int oldSize = existing & 0xFF;

    auto allocate = [&](int count) -> int {
        int run = 0;
        int start = -1;
        for (int i = 0; i < static_cast<int>(sectorFree_.size()); ++i) {
            if (sectorFree_[i]) {
                if (run == 0) start = i;
                ++run;
                if (run >= count) return start;
            } else {
                run = 0;
                start = -1;
            }
        }
        const int appendAt = static_cast<int>(sectorFree_.size());
        file_.seekp(0, std::ios::end);
        for (int i = 0; i < count; ++i) {
            file_.write(reinterpret_cast<const char*>(kEmptySector), kSectorSize);
            sectorFree_.push_back(false);
        }
        return appendAt;
    };

    if (!(startSector != 0 && oldSize == sectorsNeeded)) {
        for (int i = 0; i < oldSize; ++i) {
            if (startSector + i < static_cast<int>(sectorFree_.size())) {
                sectorFree_[startSector + i] = true;
            }
        }
        startSector = allocate(sectorsNeeded);
        for (int i = 0; i < sectorsNeeded; ++i) {
            sectorFree_[startSector + i] = false;
        }
        setOffset(chunkPos, (startSector << 8) | sectorsNeeded);
    }

    writeSector(startSector, compressed);
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    setTimestamp(chunkPos, static_cast<int>(now));
}

void RegionFile::writeSector(int sectorNumber, const std::vector<unsigned char>& data) {
    file_.seekp(static_cast<std::streamoff>(sectorNumber) * kSectorSize);
    writeBe32ToFile(file_, static_cast<std::uint32_t>(data.size() + 1));
    const char compressionType = 2; // zlib
    file_.put(compressionType);
    file_.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    file_.flush();
}

int RegionFile::getSectorData(const util::math::ChunkPos& pos) const {
    return offsets_[getIndex(pos)];
}

bool RegionFile::hasChunk(const util::math::ChunkPos& pos) const {
    return getSectorData(pos) != 0;
}

void RegionFile::setOffset(const util::math::ChunkPos& chunkPos, int value) {
    const int index = getIndex(chunkPos);
    offsets_[index] = value;
    file_.seekp(index * 4);
    writeBe32ToFile(file_, static_cast<std::uint32_t>(value));
}

void RegionFile::setTimestamp(const util::math::ChunkPos& chunkPos, int value) {
    const int index = getIndex(chunkPos);
    chunkTimestamps_[index] = value;
    file_.seekp(kSectorSize + index * 4);
    writeBe32ToFile(file_, static_cast<std::uint32_t>(value));
}

int RegionFile::getIndex(const util::math::ChunkPos& pos) const {
    return pos.getRegionRelativeX() + pos.getRegionRelativeZ() * 32;
}

} // namespace storage
} // namespace world
