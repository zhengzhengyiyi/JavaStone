#pragma once

#include "nbt/CompoundTag.h"
#include <filesystem>
#include <memory>
#include <string>

namespace nbt {

class NbtIo {
public:
    static std::shared_ptr<CompoundTag> read(const std::filesystem::path& path);
    static std::shared_ptr<CompoundTag> readCompressed(const std::filesystem::path& path);
    static void write(const std::filesystem::path& path, std::shared_ptr<CompoundTag> tag);
    static void writeCompressed(const std::filesystem::path& path, std::shared_ptr<CompoundTag> tag);
};

} // namespace nbt
