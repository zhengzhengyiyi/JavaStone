#include "util/FileNameUtil.h"

#include <regex>

namespace util {
namespace {

const char kInvalidChars[] = {'/', '\n', '\r', '\t', '\0', '\f', '`', '?', '*', '\\', '<', '>', '|', '"', ':'};

}

std::string FileNameUtil::getNextUniqueName(const std::filesystem::path& path, std::string name, const std::string& extension) {
    for (char c : kInvalidChars) {
        for (char& ch : name) {
            if (ch == c) ch = '_';
        }
    }

    static const std::regex reserved(R"(.*\.|(?:COM|CLOCK\$|CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\..*)?)",
                                     std::regex::icase);
    name = std::regex_replace(name, std::regex(R"([./"])"), "_");
    if (std::regex_match(name, reserved)) {
        name = "_" + name + "_";
    }

    int i = 0;
    static const std::regex counted(R"((.*) \((\d+)\))");
    std::smatch match;
    if (std::regex_match(name, match, counted)) {
        name = match[1].str();
        i = std::stoi(match[2].str());
    }

    const std::size_t maxLen = 255 - extension.size();
    if (name.size() > maxLen) name = name.substr(0, maxLen);

    while (true) {
        std::string candidate = name;
        if (i != 0) {
            const std::string suffix = " (" + std::to_string(i) + ")";
            if (candidate.size() + suffix.size() > maxLen) {
                candidate = candidate.substr(0, maxLen - suffix.size());
            }
            candidate += suffix;
        }
        candidate += extension;

        const std::filesystem::path full = path / candidate;
        std::error_code ec;
        if (!std::filesystem::exists(full, ec)) {
            return candidate;
        }
        ++i;
    }
}

} // namespace util
