#pragma once

#include "nbt/CompoundTag.h"

#include <filesystem>
#include <istream>
#include <ostream>

namespace nbt {

class NbtIo {
public:
    static void write(const CompoundTag& tag, std::ostream& out);
    static CompoundTag read(std::istream& in);

    static void writeCompressed(const CompoundTag& tag, const std::filesystem::path& path);
    static CompoundTag readCompressed(const std::filesystem::path& path);

    static void writeCompressed(const CompoundTag& tag, std::ostream& out);
    static CompoundTag readCompressed(std::istream& in);
};

} // namespace nbt
