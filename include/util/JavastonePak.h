#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace util {

// The JavaStone executable can carry its assets/ + data/ trees embedded as
// a zlib-deflated payload appended to the binary image (see
// tools/pack_javastone_payload.py). At startup the payload is extracted
// into <gameDir>/javastone/ whenever its content stamp changes, so the
// shipped product is a single self-contained executable.

struct EmbeddedPak {
    bool present = false;
    std::uint64_t offset = 0;   // absolute offset of payload in the exe
    std::uint64_t size = 0;     // payload size in bytes
    std::string stamp;          // 40-char sha1 hex of all packed files
};

// Locates the embedded payload by reading the exe's own footer.
// Returns present=false when the binary carries no payload (e.g. a dev
// build before the pack step ran).
EmbeddedPak readEmbeddedPak();

// The game's writable root: <gameDir>/javastone/ — saves, logs,
// options.txt, extracted assets/ and data/ all live under it.
std::filesystem::path javastoneDir(const std::filesystem::path& gameDirectory);

// Ensures <gameDir>/javastone/ exists, extracts the embedded payload when
// its stamp differs from the last extraction, and migrates any legacy
// <gameDir>/minecraft/ contents (saves, options.txt, ...) into place.
// Safe to call on every startup; returns javastoneDir().
std::filesystem::path ensureJavastoneData(const std::filesystem::path& gameDirectory);

} // namespace util
