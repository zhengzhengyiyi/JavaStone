#include "util/JavastonePak.h"

#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <limits.h>
#else
#include <unistd.h>
#endif

namespace util {
namespace {

constexpr char kPayloadMagic[8] = {'J', 'S', 'A', 'D', 'A', 'T', 'A', '1'};
constexpr char kFooterMagic[8] = {'J', 'S', 'A', 'P', 'A', 'K', '0', '1'};
constexpr std::size_t kFooterSize = 64;

std::filesystem::path ownExecutablePath() {
#ifdef _WIN32
    char buf[MAX_PATH * 4]{};
    const DWORD n = GetModuleFileNameA(nullptr, buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return {};
    return std::filesystem::path(std::string(buf, n));
#elif defined(__APPLE__)
    char buf[PATH_MAX]{};
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return {};
    std::error_code ec;
    return std::filesystem::weakly_canonical(buf, ec);
#else
    char buf[PATH_MAX]{};
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return {};
    buf[n] = '\0';
    return buf;
#endif
}

std::uint16_t readU16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}
std::uint64_t readU64(const std::uint8_t* p) {
    std::uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

bool extractPayload(const EmbeddedPak& pak,
                    const std::filesystem::path& destDir,
                    std::string& errorOut) {
    const auto exe = ownExecutablePath();
    if (exe.empty()) {
        errorOut = "cannot locate own executable";
        return false;
    }
    std::ifstream file(exe, std::ios::binary);
    if (!file) {
        errorOut = "cannot open own executable";
        return false;
    }
    file.seekg(static_cast<std::streamoff>(pak.offset));
    std::vector<std::uint8_t> blob(pak.size);
    file.read(reinterpret_cast<char*>(blob.data()),
              static_cast<std::streamsize>(blob.size()));
    if (!file) {
        errorOut = "short read of embedded payload";
        return false;
    }
    if (pak.size < 16 || std::memcmp(blob.data(), kPayloadMagic, 8) != 0) {
        errorOut = "embedded payload magic mismatch";
        return false;
    }

    std::size_t pos = 8;
    const std::uint64_t count = readU64(blob.data() + pos);
    pos += 8;
    std::error_code ec;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (pos + 2 + 8 + 8 > blob.size()) {
            errorOut = "truncated payload entry header";
            return false;
        }
        const std::uint16_t pathLen = readU16(blob.data() + pos);
        pos += 2;
        const std::uint64_t usize = readU64(blob.data() + pos);
        pos += 8;
        const std::uint64_t csize = readU64(blob.data() + pos);
        pos += 8;
        if (pos + pathLen + csize > blob.size()) {
            errorOut = "truncated payload entry";
            return false;
        }
        std::string relPath(reinterpret_cast<const char*>(blob.data() + pos),
                            pathLen);
        pos += pathLen;
        const std::uint8_t* cdata = blob.data() + pos;
        pos += csize;

        // Path safety: entries are "assets/..." or "data/..." — reject
        // anything that could escape destDir.
        if (relPath.empty() || relPath.find("..") != std::string::npos ||
            relPath.front() == '/' || relPath.find('\\') != std::string::npos) {
            errorOut = "unsafe payload path: " + relPath;
            return false;
        }
        std::vector<std::uint8_t> raw(usize);
        uLongf destLen = static_cast<uLongf>(usize);
        if (usize > 0 &&
            uncompress(raw.data(), &destLen, cdata,
                       static_cast<uLong>(csize)) != Z_OK) {
            errorOut = "zlib inflate failed for " + relPath;
            return false;
        }
        const auto outPath = destDir / std::filesystem::path(relPath);
        std::filesystem::create_directories(outPath.parent_path(), ec);
        std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            errorOut = "cannot write " + relPath;
            return false;
        }
        if (usize > 0) out.write(reinterpret_cast<const char*>(raw.data()),
                                 static_cast<std::streamsize>(usize));
    }
    return true;
}

} // namespace

EmbeddedPak readEmbeddedPak() {
    EmbeddedPak info;
    const auto exe = ownExecutablePath();
    if (exe.empty()) return info;
    std::ifstream file(exe, std::ios::binary | std::ios::ate);
    if (!file) return info;
    const auto end = file.tellg();
    if (end < static_cast<std::streamoff>(kFooterSize)) return info;
    file.seekg(end - static_cast<std::streamoff>(kFooterSize));
    std::uint8_t footer[kFooterSize];
    file.read(reinterpret_cast<char*>(footer), kFooterSize);
    if (!file || std::memcmp(footer, kFooterMagic, 8) != 0) return info;
    const std::uint64_t offset = readU64(footer + 8);
    const std::uint64_t size = readU64(footer + 16);
    if (offset + size + kFooterSize !=
        static_cast<std::uint64_t>(end)) {
        return info;
    }
    info.present = true;
    info.offset = offset;
    info.size = size;
    info.stamp.assign(reinterpret_cast<const char*>(footer + 24), 40);
    return info;
}

std::filesystem::path javastoneDir(const std::filesystem::path& gameDirectory) {
    return gameDirectory / "javastone";
}

std::filesystem::path ensureJavastoneData(
    const std::filesystem::path& gameDirectory) {
    const auto jsDir = javastoneDir(gameDirectory);
    std::error_code ec;
    std::filesystem::create_directories(jsDir, ec);

    const EmbeddedPak pak = readEmbeddedPak();
    if (pak.present) {
        const auto stampFile = jsDir / ".pakstamp";
        std::string currentStamp;
        {
            std::ifstream in(stampFile, std::ios::binary);
            if (in) {
                char buf[41]{};
                in.read(buf, 40);
                currentStamp.assign(buf, in.gcount());
            }
        }
        if (currentStamp != pak.stamp) {
            // Stamp mismatch: rebuild the extracted trees from scratch so
            // deleted/renamed assets can't linger.
            std::filesystem::remove_all(jsDir / "assets", ec);
            std::filesystem::remove_all(jsDir / "data", ec);
            std::string error;
            if (extractPayload(pak, jsDir, error)) {
                std::ofstream stampOut(stampFile, std::ios::binary |
                                                    std::ios::trunc);
                stampOut << pak.stamp;
            } else {
                // Keep the old stamp so a broken payload doesn't loop;
                // fall through — assetRoot resolution will find nothing
                // and the caller's error surfaces normally.
                std::fprintf(stderr,
                    "[JavastonePak] payload extraction failed: %s\n",
                    error.c_str());
            }
        }
    }

    // Migrate legacy <gameDir>/minecraft/ contents (saves, options.txt,
    // logs, maps, skins, server_icons) into javastone/ — move each top-
    // level entry that doesn't already exist at the destination.
    const auto legacy = gameDirectory / "minecraft";
    if (std::filesystem::exists(legacy, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(legacy, ec)) {
            const auto dest = jsDir / entry.path().filename();
            if (!std::filesystem::exists(dest, ec)) {
                std::filesystem::rename(entry.path(), dest, ec);
            }
        }
        // Remove the legacy dir once everything moved (or it was empty).
        std::error_code ec2;
        if (std::filesystem::is_empty(legacy, ec2))
            std::filesystem::remove(legacy, ec2);
    }
    return jsDir;
}

} // namespace util
