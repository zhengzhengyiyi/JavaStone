#include "world/WorldSaveHandler.h"

#include "network/Packets.h"
#include "world/ChunkSerializer.h"
#include "world/ChunkDistance.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include <zlib.h>

// Placeholder forward declarations for missing types
class DataFixer;
class PlayerEntity;
class CompoundTag;
class MinecraftServer;
class StructureManager;
class LevelProperties;

namespace world {
namespace {

constexpr std::size_t REGION_HEADER_SIZE = 8192;
constexpr std::size_t REGION_SECTOR_SIZE = 4096;
constexpr std::size_t REGION_CHUNK_COUNT = 1024;

std::uint32_t readBigEndian(const std::uint8_t* bytes) {
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) |
           static_cast<std::uint32_t>(bytes[3]);
}

void writeBigEndian(std::uint8_t* bytes, std::uint32_t value) {
    bytes[0] = static_cast<std::uint8_t>(value >> 24);
    bytes[1] = static_cast<std::uint8_t>(value >> 16);
    bytes[2] = static_cast<std::uint8_t>(value >> 8);
    bytes[3] = static_cast<std::uint8_t>(value);
}

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

bool decompressChunk(const std::uint8_t* compressed, std::size_t size,
                     std::uint8_t compression, std::vector<std::uint8_t>& output) {
    int windowBits = MAX_WBITS;
    if (compression == 1) windowBits += 16;
    else if (compression == 3) windowBits = -MAX_WBITS;
    else if (compression != 2) return false;

    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed));
    stream.avail_in = static_cast<uInt>(size);
    if (inflateInit2(&stream, windowBits) != Z_OK) return false;

    std::array<std::uint8_t, 16384> buffer{};
    int result = Z_OK;
    while (result == Z_OK) {
        stream.next_out = buffer.data();
        stream.avail_out = static_cast<uInt>(buffer.size());
        result = inflate(&stream, Z_NO_FLUSH);
        const std::size_t produced = buffer.size() - stream.avail_out;
        output.insert(output.end(), buffer.begin(), buffer.begin() + produced);
    }
    inflateEnd(&stream);
    return result == Z_STREAM_END;
}

bool readChunkNbt(const std::filesystem::path& path, std::size_t index,
                  std::vector<std::uint8_t>& nbt) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),
                                   std::istreambuf_iterator<char>());
    if (bytes.size() < REGION_HEADER_SIZE || index >= REGION_CHUNK_COUNT) return false;
    const std::size_t header = index * 4;
    const std::uint32_t sectorOffset = (static_cast<std::uint32_t>(bytes[header]) << 16) |
                                       (static_cast<std::uint32_t>(bytes[header + 1]) << 8) |
                                       bytes[header + 2];
    const std::uint32_t sectorCount = bytes[header + 3];
    const std::size_t start = static_cast<std::size_t>(sectorOffset) * REGION_SECTOR_SIZE;
    if (sectorOffset < 2 || sectorCount == 0 || start + 5 > bytes.size()) return false;
    const std::uint32_t length = readBigEndian(bytes.data() + start);
    if (length < 2 || length > static_cast<std::size_t>(sectorCount) * REGION_SECTOR_SIZE - 4 ||
        start + 4 + length > bytes.size()) return false;
    return decompressChunk(bytes.data() + start + 5, length - 1, bytes[start + 4], nbt);
}

struct RegionData {
    std::array<std::vector<std::uint8_t>, REGION_CHUNK_COUNT> chunks;
    std::array<std::uint32_t, REGION_CHUNK_COUNT> timestamps{};
};

void readRegion(const std::filesystem::path& path, RegionData& region) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return;
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),
                                   std::istreambuf_iterator<char>());
    if (bytes.size() < REGION_HEADER_SIZE) return;

    for (std::size_t index = 0; index < REGION_CHUNK_COUNT; ++index) {
        const std::size_t header = index * 4;
        const std::uint32_t sectorOffset = (static_cast<std::uint32_t>(bytes[header]) << 16) |
                                           (static_cast<std::uint32_t>(bytes[header + 1]) << 8) |
                                           bytes[header + 2];
        const std::uint32_t sectorCount = bytes[header + 3];
        const std::size_t start = static_cast<std::size_t>(sectorOffset) * REGION_SECTOR_SIZE;
        if (sectorOffset < 2 || sectorCount == 0 || start + 5 > bytes.size()) continue;
        const std::uint32_t length = readBigEndian(bytes.data() + start);
        if (length == 0 || length > static_cast<std::size_t>(sectorCount) * REGION_SECTOR_SIZE - 4 ||
            start + 4 + length > bytes.size()) continue;
        region.chunks[index].assign(bytes.begin() + start, bytes.begin() + start + 4 + length);
        region.timestamps[index] = readBigEndian(bytes.data() + REGION_SECTOR_SIZE + header);
    }
}

bool writeRegion(const std::filesystem::path& path, const RegionData& region,
                 std::uint32_t currentTimestamp) {
    std::vector<std::uint8_t> bytes(REGION_HEADER_SIZE, 0);
    std::uint32_t nextSector = 2;
    for (std::size_t index = 0; index < REGION_CHUNK_COUNT; ++index) {
        const auto& record = region.chunks[index];
        if (record.empty()) continue;
        const std::size_t sectorCount = (record.size() + REGION_SECTOR_SIZE - 1) / REGION_SECTOR_SIZE;
        if (sectorCount == 0 || sectorCount > 255 || nextSector > 0xFFFFFF) return false;

        const std::size_t header = index * 4;
        bytes[header] = static_cast<std::uint8_t>(nextSector >> 16);
        bytes[header + 1] = static_cast<std::uint8_t>(nextSector >> 8);
        bytes[header + 2] = static_cast<std::uint8_t>(nextSector);
        bytes[header + 3] = static_cast<std::uint8_t>(sectorCount);
        writeBigEndian(bytes.data() + REGION_SECTOR_SIZE + header,
                       region.timestamps[index] == 0 ? currentTimestamp : region.timestamps[index]);

        const std::size_t destination = static_cast<std::size_t>(nextSector) * REGION_SECTOR_SIZE;
        bytes.resize(destination + sectorCount * REGION_SECTOR_SIZE, 0);
        std::copy(record.begin(), record.end(), bytes.begin() + destination);
        nextSector += static_cast<std::uint32_t>(sectorCount);
    }

    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!output) return false;
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(path, error);
        error.clear();
        std::filesystem::rename(temporary, path, error);
    }
    if (error) {
        std::filesystem::remove(temporary);
        return false;
    }
    return true;
}

} // namespace

// Constructor
WorldSaveHandler::WorldSaveHandler(const std::string& worldName,
                                  MinecraftServer* server, DataFixer* dataFixer)
    : worldName_(worldName)
    , saveStartTime_(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count())
    , structureManager_(nullptr)
    , dataFixer_(dataFixer) {
    // Create world directory (worldName_ is the full path)
    std::filesystem::path worldDir(worldName_);
    std::filesystem::create_directories(worldDir);

    std::cout << "WorldSaveHandler: Created directory: " << worldDir.string() << std::endl;

    // Create playerdata directory if server is provided
    if (server != nullptr) {
        std::filesystem::path playerDataDir = worldDir / "playerdata";
        std::filesystem::create_directories(playerDataDir);
        // StructureManager would be created here if implemented
        // this.structureManager = new StructureManager(server, this.worldDir, dataFixer);
    }

    // Write session lock to prevent concurrent access
    writeSessionLock();
}

// World save/load methods
void WorldSaveHandler::saveWorld(LevelProperties* levelProperties, CompoundTag* compoundTag) {
    // TODO: Requires NBT (Named Binary Tag) implementation
    // Java reference:
    // levelProperties.setVersion(19133);
    // CompoundTag compoundTag2 = levelProperties.cloneWorldTag(compoundTag);
    // CompoundTag compoundTag3 = new CompoundTag();
    // compoundTag3.put("Data", compoundTag2);
    // Write to level.dat_new, rename to level.dat, etc.

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path levelDatNew = worldDir / "level.dat_new";
    std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    std::filesystem::path levelDat = worldDir / "level.dat";

    // For now, just create empty level.dat to indicate world exists
    // Once NBT is implemented, this should write actual level data
    std::ofstream file(levelDatNew, std::ios::binary);
    if (file.is_open()) {
        // Placeholder: write minimal marker
        const char marker[] = "JAVASTONE_LEVEL";
        file.write(marker, sizeof(marker));
        file.close();

        // Atomic rename pattern from Java
        if (std::filesystem::exists(levelDatOld)) {
            std::filesystem::remove(levelDatOld);
        }
        if (std::filesystem::exists(levelDat)) {
            std::filesystem::rename(levelDat, levelDatOld);
        }
        std::filesystem::rename(levelDatNew, levelDat);
        if (std::filesystem::exists(levelDatNew)) {
            std::filesystem::remove(levelDatNew);
        }
    }
}

void WorldSaveHandler::saveWorld(LevelProperties* levelProperties) {
    saveWorld(levelProperties, nullptr);
}

bool WorldSaveHandler::saveChunks(const network::WorldSnapshot& snapshot, std::int64_t lastUpdate) {
    if (!snapshot.isValid() || snapshot.minY != 0 || snapshot.height < 256) return false;

    const std::filesystem::path regionDirectory = std::filesystem::path(worldName_) / "region";
    std::error_code error;
    std::filesystem::create_directories(regionDirectory, error);
    if (error) return false;

    std::map<std::pair<int, int>, RegionData> regions;
    const int minChunkX = floorDiv(snapshot.originX, 16);
    const int minChunkZ = floorDiv(snapshot.originZ, 16);
    const int maxChunkX = floorDiv(static_cast<int>(static_cast<std::int64_t>(snapshot.originX) + snapshot.width - 1), 16);
    const int maxChunkZ = floorDiv(static_cast<int>(static_cast<std::int64_t>(snapshot.originZ) + snapshot.depth - 1), 16);
    for (int chunkZ = minChunkZ; chunkZ <= maxChunkZ; ++chunkZ) {
        for (int chunkX = minChunkX; chunkX <= maxChunkX; ++chunkX) {
            const std::size_t snapshotChunkIndex = static_cast<std::size_t>(chunkX - minChunkX) +
                static_cast<std::size_t>(chunkZ - minChunkZ) * (snapshot.width / 16);
            if (!snapshot.loadedChunks.empty() &&
                (snapshotChunkIndex >= snapshot.loadedChunks.size() || !snapshot.loadedChunks[snapshotChunkIndex])) continue;
            const int regionX = floorDiv(chunkX, 32);
            const int regionZ = floorDiv(chunkZ, 32);
            const auto key = std::make_pair(regionX, regionZ);
            auto found = regions.find(key);
            if (found == regions.end()) {
                RegionData data;
                const std::filesystem::path path = regionDirectory /
                    ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
                readRegion(path, data);
                found = regions.emplace(key, std::move(data)).first;
            }

            const std::size_t localIndex = static_cast<std::size_t>(chunkX - regionX * 32) +
                                           static_cast<std::size_t>(chunkZ - regionZ * 32) * 32;
            const auto nbt = ChunkSerializer::serialize(snapshot, chunkX, chunkZ, lastUpdate);
            std::vector<std::uint8_t>& record = found->second.chunks[localIndex];
            uLongf compressedSize = compressBound(static_cast<uLong>(nbt.size()));
            std::vector<std::uint8_t> compressed(compressedSize);
            if (compress2(compressed.data(), &compressedSize, nbt.data(),
                          static_cast<uLong>(nbt.size()), Z_DEFAULT_COMPRESSION) != Z_OK) return false;
            compressed.resize(compressedSize);
            record.resize(compressed.size() + 5);
            writeBigEndian(record.data(), static_cast<std::uint32_t>(compressed.size() + 1));
            record[4] = 2;
            std::copy(compressed.begin(), compressed.end(), record.begin() + 5);
            found->second.timestamps[localIndex] = 0;
        }
    }

    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto timestamp = static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now).count());
    for (const auto& entry : regions) {
        const auto& [regionX, regionZ] = entry.first;
        const std::filesystem::path path = regionDirectory /
            ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
        if (!writeRegion(path, entry.second, timestamp)) return false;
    }
    return true;
}

bool WorldSaveHandler::loadChunk(network::WorldSnapshot& snapshot, int chunkX, int chunkZ) const {
    const int regionX = floorDiv(chunkX, 32);
    const int regionZ = floorDiv(chunkZ, 32);
    const std::size_t localIndex = static_cast<std::size_t>(chunkX - regionX * 32) +
                                   static_cast<std::size_t>(chunkZ - regionZ * 32) * 32;
    const std::filesystem::path path = std::filesystem::path(worldName_) / "region" /
        ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
    std::vector<std::uint8_t> nbt;
    return readChunkNbt(path, localIndex, nbt) && ChunkSerializer::deserialize(nbt, chunkX, chunkZ, snapshot);
}

bool WorldSaveHandler::loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed) {
    const int centerChunkX = floorDiv(snapshot.originX + snapshot.width / 2, 16);
    const int centerChunkZ = floorDiv(snapshot.originZ + snapshot.depth / 2, 16);
    const int radius = std::max(snapshot.width, snapshot.depth) / 32;
    return loadOrGenerateChunks(snapshot, worldSeed, centerChunkX, centerChunkZ, radius, false);
}

bool WorldSaveHandler::loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed,
                                             int centerChunkX, int centerChunkZ, int radius,
                                             bool circular,
                                             const std::function<void(int, int, std::vector<std::uint16_t>,
                                                                      std::vector<std::uint8_t>)>& onChunkLoaded) {
    if (!snapshot.isValid() || snapshot.minY != 0 || snapshot.height < 256 ||
        snapshot.originX % 16 != 0 || snapshot.originZ % 16 != 0 ||
        snapshot.width % 16 != 0 || snapshot.depth % 16 != 0 || radius < 0) return false;

    snapshot.loadedChunks.assign(static_cast<std::size_t>(snapshot.width / 16) * (snapshot.depth / 16), 0);

    std::vector<std::pair<int, int>> chunkOffsets;
    chunkOffsets.reserve(static_cast<std::size_t>(snapshot.width / 16) * (snapshot.depth / 16));
    for (int offsetZ = 0; offsetZ < snapshot.depth; offsetZ += 16) {
        for (int offsetX = 0; offsetX < snapshot.width; offsetX += 16) {
            chunkOffsets.emplace_back(offsetX, offsetZ);
        }
    }
    std::sort(chunkOffsets.begin(), chunkOffsets.end(), [&](const auto& first, const auto& second) {
        const int firstX = snapshot.originX / 16 + first.first / 16 - centerChunkX;
        const int firstZ = snapshot.originZ / 16 + first.second / 16 - centerChunkZ;
        const int secondX = snapshot.originX / 16 + second.first / 16 - centerChunkX;
        const int secondZ = snapshot.originZ / 16 + second.second / 16 - centerChunkZ;
         return std::make_tuple(firstX * firstX + firstZ * firstZ, firstZ, firstX) <
             std::make_tuple(secondX * secondX + secondZ * secondZ, secondZ, secondX);
    });

    for (const auto& [offsetX, offsetZ] : chunkOffsets) {
            const int chunkX = snapshot.originX / 16 + offsetX / 16;
            const int chunkZ = snapshot.originZ / 16 + offsetZ / 16;
            const int distanceX = chunkX - centerChunkX;
            const int distanceZ = chunkZ - centerChunkZ;
            if (circular && !ChunkDistance::isWithinCircularViewDistance(distanceX, distanceZ, radius)) continue;

            const std::size_t snapshotChunkIndex = static_cast<std::size_t>(offsetX / 16) +
                static_cast<std::size_t>(offsetZ / 16) * (snapshot.width / 16);
            std::vector<std::uint16_t> chunkBlocks;
            std::vector<std::uint8_t> chunkBiomes;
            if (loadChunk(snapshot, chunkX, chunkZ)) {
                chunkBlocks.resize(16 * 16 * 256);
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x] =
                                snapshot.getBlock(offsetX + x, y, offsetZ + z);
                        }
                    }
                }
                chunkBiomes.resize(16 * 16, 1);
                if (!snapshot.biomes.empty()) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            chunkBiomes[z * 16 + x] = snapshot.biomes[
                                static_cast<std::size_t>(offsetZ + z) * snapshot.width + offsetX + x];
                        }
                    }
                }
            } else {
                chunkBlocks = ChunkSerializer::generateBlockVolume(
                    worldSeed, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
                chunkBiomes = ChunkSerializer::generateBiomeMap(
                    worldSeed, chunkX * 16, chunkZ * 16, 16, 16);
                for (int z = 0; z < 16; ++z) {
                    for (int x = 0; x < 16; ++x) {
                        if (!snapshot.biomes.empty()) {
                            snapshot.biomes[static_cast<std::size_t>(offsetZ + z) * snapshot.width + offsetX + x] =
                                chunkBiomes[static_cast<std::size_t>(z) * 16 + x];
                        }
                    }
                }
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            const std::size_t snapshotIndex =
                                (static_cast<std::size_t>(offsetZ + z) * snapshot.width + offsetX + x) +
                                static_cast<std::size_t>(y) * snapshot.width * snapshot.depth;
                            snapshot.blocks[snapshotIndex] = chunkBlocks[
                                (static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                        }
                    }
                }
            }
            snapshot.loadedChunks[snapshotChunkIndex] = 1;
            if (onChunkLoaded) {
                onChunkLoaded(chunkX, chunkZ, std::move(chunkBlocks), std::move(chunkBiomes));
            }
    }
    return saveChunks(snapshot);
}

// Session lock methods
void WorldSaveHandler::writeSessionLock() {
    std::filesystem::path worldDir(worldName_);
    std::filesystem::path sessionLock = worldDir / "session.lock";

    std::ofstream file(sessionLock, std::ios::binary);
    if (file.is_open()) {
        file.write(reinterpret_cast<const char*>(&saveStartTime_), sizeof(saveStartTime_));
        file.close();
    } else {
        std::cerr << "Failed to write session lock for world: " << worldName_ << std::endl;
    }
}

void WorldSaveHandler::checkSessionLock() {
    std::filesystem::path worldDir(worldName_);
    std::filesystem::path sessionLock = worldDir / "session.lock";

    if (!std::filesystem::exists(sessionLock)) {
        std::cerr << "Session lock file not found for world: " << worldName_ << std::endl;
        return;
    }

    std::ifstream file(sessionLock, std::ios::binary);
    if (file.is_open()) {
        std::int64_t savedTime;
        file.read(reinterpret_cast<char*>(&savedTime), sizeof(savedTime));
        file.close();

        if (savedTime != saveStartTime_) {
            std::cerr << "Session lock mismatch for world: " << worldName_
                      << " (saved: " << savedTime << ", current: " << saveStartTime_ << ")" << std::endl;
            // In Java, this throws SessionLockException
        }
    } else {
        std::cerr << "Failed to read session lock for world: " << worldName_ << std::endl;
    }
}

// Properties read
LevelProperties* WorldSaveHandler::readProperties() {
    // TODO: Requires NBT implementation
    // Java reference:
    // Try to read level.dat, fallback to level.dat_old
    // return LevelStorage.readLevelProperties(file, this.dataFixer);

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path levelDat = worldDir / "level.dat";

    if (std::filesystem::exists(levelDat)) {
        // Once NBT is implemented, parse and return LevelProperties
        return nullptr;
    }

    std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    if (std::filesystem::exists(levelDatOld)) {
        // Once NBT is implemented, parse and return LevelProperties
        return nullptr;
    }

    return nullptr;
}

// Player data methods
void WorldSaveHandler::savePlayerData(PlayerEntity* playerEntity) {
    // TODO: Requires NBT implementation and PlayerEntity::toTag()
    // Java reference:
    // CompoundTag compoundTag = playerEntity.toTag(new CompoundTag());
    // File file = new File(this.playerDataDir, playerEntity.getUuidAsString() + ".dat.tmp");
    // File file2 = new File(this.playerDataDir, playerEntity.getUuidAsString() + ".dat");
    // NbtIo.writeCompressed(compoundTag, new FileOutputStream(file));
    // Atomic rename pattern

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path playerDataDir = worldDir / "playerdata";
    std::filesystem::create_directories(playerDataDir);

    // Placeholder: create empty player data file
    std::ofstream file(playerDataDir / "player.dat.tmp");
    if (file.is_open()) {
        file.close();
        std::filesystem::rename(playerDataDir / "player.dat.tmp",
                                playerDataDir / "player.dat");
    }
}

CompoundTag* WorldSaveHandler::loadPlayerData(PlayerEntity* playerEntity) {
    // TODO: Requires NBT implementation and PlayerEntity::fromTag()
    // Java reference:
    // Read from playerdata/uuid.dat
    // Apply data fixer if needed

    return nullptr;
}

std::vector<std::string> WorldSaveHandler::getSavedPlayerIds() {
    std::vector<std::string> playerIds;

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path playerDataDir = worldDir / "playerdata";

    if (!std::filesystem::exists(playerDataDir)) {
        return playerIds;
    }

    for (const auto& entry : std::filesystem::directory_iterator(playerDataDir)) {
        if (entry.path().extension() == ".dat") {
            std::string filename = entry.path().stem().string();
            playerIds.push_back(filename);
        }
    }

    return playerIds;
}

// Accessors
StructureManager* WorldSaveHandler::getStructureManager() {
    return structureManager_;
}

DataFixer* WorldSaveHandler::getDataFixer() {
    return dataFixer_;
}

} // namespace world
