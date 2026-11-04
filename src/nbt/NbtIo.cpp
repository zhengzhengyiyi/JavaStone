#include "nbt/NbtIo.h"
#include <fstream>
#include <zlib.h>

namespace nbt {

std::shared_ptr<CompoundTag> NbtIo::read(const std::filesystem::path& path) {
    // TODO: Implement uncompressed NBT reading
    return std::make_shared<CompoundTag>();
}

std::shared_ptr<CompoundTag> NbtIo::readCompressed(const std::filesystem::path& path) {
    // TODO: Implement gzip-compressed NBT reading
    return std::make_shared<CompoundTag>();
}

void NbtIo::write(const std::filesystem::path& path, std::shared_ptr<CompoundTag> tag) {
    // TODO: Implement uncompressed NBT writing
    (void)path;
    (void)tag;
}

void NbtIo::writeCompressed(const std::filesystem::path& path, std::shared_ptr<CompoundTag> tag) {
    // TODO: Implement gzip-compressed NBT writing
    (void)path;
    (void)tag;
}

} // namespace nbt
