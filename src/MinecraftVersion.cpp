#include "MinecraftVersion.h"
#include "network/ProtocolVersion.h"

#include <array>
#include <cstdint>
#include <random>

namespace Version {
namespace {

std::string generateId() {
    thread_local std::mt19937_64 generator(std::random_device{}());
    std::array<std::uint8_t, 16> bytes{};
    for (std::uint8_t& byte : bytes) {
        byte = static_cast<std::uint8_t>(generator());
    }
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0f) | 0x40);
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3f) | 0x80);

    constexpr char digits[] = "0123456789abcdef";
    std::string value;
    value.reserve(32);
    for (const std::uint8_t byte : bytes) {
        value.push_back(digits[byte >> 4]);
        value.push_back(digits[byte & 0x0f]);
    }
    return value;
}

} // namespace

MinecraftVersion MinecraftVersion::create() {
    return MinecraftVersion();
}

MinecraftVersion::MinecraftVersion() : id_(generateId()) {}

MinecraftVersion::~MinecraftVersion() = default;

std::string MinecraftVersion::id() const { return id_; }

std::string MinecraftVersion::getName() const {
    return network::MINECRAFT_VERSION_NAME;
}

} // namespace Version
