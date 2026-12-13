#pragma once

#include <exception>
#include <string>

namespace world::level::storage {

// Java net.minecraft.world.level.storage.LevelStorageException — thrown by
// LevelStorage operations when a save cannot be read or written (corrupt
// level.dat, IO failures, lock conflicts).
class LevelStorageException : public std::exception {
public:
    explicit LevelStorageException(std::string message)
        : message_(std::move(message)) {}

    const char* what() const noexcept override { return message_.c_str(); }

private:
    std::string message_;
};

} // namespace world::level::storage
