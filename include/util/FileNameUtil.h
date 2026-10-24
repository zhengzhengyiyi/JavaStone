#pragma once

#include <filesystem>
#include <string>

namespace util {

class FileNameUtil {
public:
    static std::string getNextUniqueName(const std::filesystem::path& path, std::string name, const std::string& extension);
};

} // namespace util
