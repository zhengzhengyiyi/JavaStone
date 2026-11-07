#include "server/world/ServerWorld.h"
#include "block/Blocks.h"
#include "world/ChunkSerializer.h"

#include <cmath>
#include <queue>
#include <unordered_set>

namespace server::world {
namespace {

int floorDivChunk(int value) {
    return value >= 0 ? value / 32 : (value - 31) / 32;
}

}

ServerWorld::ServerWorld(std::int64_t seed) : seed_(seed) {
    // ChunkGenerator will be implemented later
}

bool ServerWorld::generateChunk(int chunkX, int chunkZ,
                               std::vector<std::uint16_t>& blocks,
                               std::vector<std::uint8_t>& biomes) {
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        if (ChunkData* chunk = findChunkLocked(chunkX, chunkZ)) {
            blocks = chunk->blocks;
            biomes = chunk->biomes;
            return true;
        }
    }
    // Generate outside the lock: terrain generation is expensive and would
    // otherwise stall every getBlock/collides query for its whole duration.
    ChunkData data = makeChunkData(chunkX, chunkZ);
    std::lock_guard<std::mutex> lock(chunksMutex_);
    auto [iterator, inserted] = chunks_.try_emplace({chunkX, chunkZ}, std::move(data));
    blocks = iterator->second.blocks;
    biomes = iterator->second.biomes;
    return !inserted;
}

std::uint16_t ServerWorld::getBlock(int x, int y, int z) {
    if (y < 0 || y >= 256) return 0;
    const int chunkX = static_cast<int>(std::floor(x / 16.0));
    const int chunkZ = static_cast<int>(std::floor(z / 16.0));
    const int localX = x - chunkX * 16;
    const int localZ = z - chunkZ * 16;
    const std::size_t index = (static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX;
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        if (const ChunkData* chunk = findChunkLocked(chunkX, chunkZ)) {
            return chunk->blocks[index];
        }
    }
    ensureChunk(chunkX, chunkZ);
    std::lock_guard<std::mutex> lock(chunksMutex_);
    if (const ChunkData* chunk = findChunkLocked(chunkX, chunkZ)) {
        return chunk->blocks[index];
    }
    return 0;
}

bool ServerWorld::setBlock(int x, int y, int z, std::uint16_t blockId) {
    const bool changed = setBlockRaw(x, y, z, blockId);
    if (changed) updateWaterAround(x, y, z);
    return changed;
}

bool ServerWorld::setBlockRaw(int x, int y, int z, std::uint16_t blockId) {
    if (y < 0 || y >= 256) return false;
    const int chunkX = static_cast<int>(std::floor(x / 16.0));
    const int chunkZ = static_cast<int>(std::floor(z / 16.0));
    const int localX = x - chunkX * 16;
    const int localZ = z - chunkZ * 16;
    const std::size_t index = (static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX;
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        if (ChunkData* chunk = findChunkLocked(chunkX, chunkZ)) {
            std::uint16_t& currentBlock = chunk->blocks[index];
            if (currentBlock == blockId) return true;
            currentBlock = blockId;
            dirtyChunks_[{chunkX, chunkZ}] = ++chunkRevision_;
            return true;
        }
    }
    ensureChunk(chunkX, chunkZ);
    std::lock_guard<std::mutex> lock(chunksMutex_);
    ChunkData* chunk = findChunkLocked(chunkX, chunkZ);
    if (!chunk) return false;
    std::uint16_t& currentBlock = chunk->blocks[index];
    if (currentBlock == blockId) return true;
    currentBlock = blockId;
    dirtyChunks_[{chunkX, chunkZ}] = ++chunkRevision_;
    return true;
}

void ServerWorld::setChunkData(int chunkX, int chunkZ, std::vector<std::uint16_t> blocks,
                               std::vector<std::uint8_t> biomes) {
    if (blocks.size() != 16u * 16u * 256u || biomes.size() != 16u * 16u) return;
    std::lock_guard<std::mutex> lock(chunksMutex_);
    ChunkData& chunk = chunks_[{chunkX, chunkZ}];
    chunk.blocks = std::move(blocks);
    chunk.biomes = std::move(biomes);
    dirtyChunks_.erase({chunkX, chunkZ});
}

bool ServerWorld::collides(const Math::Box& box) {
    const int minX = static_cast<int>(std::floor(box.x1 + 1.0e-7));
    const int minY = static_cast<int>(std::floor(box.y1 + 1.0e-7));
    const int minZ = static_cast<int>(std::floor(box.z1 + 1.0e-7));
    const int maxX = static_cast<int>(std::floor(box.x2 - 1.0e-7));
    const int maxY = static_cast<int>(std::floor(box.y2 - 1.0e-7));
    const int maxZ = static_cast<int>(std::floor(box.z2 - 1.0e-7));
    // Make sure every chunk the box can touch exists before taking the lock;
    // generation happens outside chunksMutex_ inside ensureChunk.
    const int minChunkX = static_cast<int>(std::floor(minX / 16.0));
    const int maxChunkX = static_cast<int>(std::floor(maxX / 16.0));
    const int minChunkZ = static_cast<int>(std::floor(minZ / 16.0));
    const int maxChunkZ = static_cast<int>(std::floor(maxZ / 16.0));
    for (int chunkZ = minChunkZ; chunkZ <= maxChunkZ; ++chunkZ) {
        for (int chunkX = minChunkX; chunkX <= maxChunkX; ++chunkX) {
            ensureChunk(chunkX, chunkZ);
        }
    }

    // Hold the chunk lock for the whole box instead of once per block; animal
    // AI issues many of these queries per tick.
    std::lock_guard<std::mutex> lock(chunksMutex_);
    for (int y = minY; y <= maxY; ++y) {
        if (y < 0 || y >= 256) continue;
        for (int z = minZ; z <= maxZ; ++z) {
            for (int x = minX; x <= maxX; ++x) {
                const int chunkX = static_cast<int>(std::floor(x / 16.0));
                const int chunkZ = static_cast<int>(std::floor(z / 16.0));
                const int localX = x - chunkX * 16;
                const int localZ = z - chunkZ * 16;
                const ChunkData* chunk = findChunkLocked(chunkX, chunkZ);
                if (!chunk) continue;
                const std::uint16_t blockId =
                    chunk->blocks[(static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX];
                if (!block::Blocks::fromRawId(blockId).solid) continue;
                if (box.intersects(x, y, z, x + 1.0, y + 1.0, z + 1.0)) return true;
            }
        }
    }
    return false;
}

std::optional<::network::WorldSnapshot> ServerWorld::createSnapshot() const {
    std::lock_guard<std::mutex> lock(chunksMutex_);
    if (chunks_.empty()) return std::nullopt;

    int minChunkX = chunks_.begin()->first.first;
    int maxChunkX = minChunkX;
    int minChunkZ = chunks_.begin()->first.second;
    int maxChunkZ = minChunkZ;
    for (const auto& [coordinates, chunk] : chunks_) {
        (void)chunk;
        minChunkX = std::min(minChunkX, coordinates.first);
        maxChunkX = std::max(maxChunkX, coordinates.first);
        minChunkZ = std::min(minChunkZ, coordinates.second);
        maxChunkZ = std::max(maxChunkZ, coordinates.second);
    }

    ::network::WorldSnapshot snapshot;
    snapshot.originX = minChunkX * 16;
    snapshot.originZ = minChunkZ * 16;
    snapshot.minY = 0;
    snapshot.width = (maxChunkX - minChunkX + 1) * 16;
    snapshot.depth = (maxChunkZ - minChunkZ + 1) * 16;
    snapshot.height = 256;
    snapshot.blocks.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth * snapshot.height, 0);
    snapshot.biomes.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth, 0);
    snapshot.loadedChunks.assign(static_cast<std::size_t>(snapshot.width / 16) *
                                 (snapshot.depth / 16), 0);

    for (const auto& [coordinates, chunk] : chunks_) {
        const int offsetChunkX = coordinates.first - minChunkX;
        const int offsetChunkZ = coordinates.second - minChunkZ;
        const std::size_t chunkIndex = static_cast<std::size_t>(offsetChunkZ) *
            (snapshot.width / 16) + offsetChunkX;
        snapshot.loadedChunks[chunkIndex] = 1;
        for (int y = 0; y < 256; ++y) {
            for (int z = 0; z < 16; ++z) {
                const std::size_t source = (static_cast<std::size_t>(y) * 16 + z) * 16;
                const std::size_t destination = (static_cast<std::size_t>(y) * snapshot.depth +
                    static_cast<std::size_t>(offsetChunkZ * 16 + z)) * snapshot.width +
                    static_cast<std::size_t>(offsetChunkX * 16);
                std::copy_n(chunk.blocks.begin() + static_cast<std::ptrdiff_t>(source), 16,
                            snapshot.blocks.begin() + static_cast<std::ptrdiff_t>(destination));
            }
        }
        for (int z = 0; z < 16; ++z) {
            const std::size_t source = static_cast<std::size_t>(z) * 16;
            const std::size_t destination = static_cast<std::size_t>(offsetChunkZ * 16 + z) *
                snapshot.width + static_cast<std::size_t>(offsetChunkX * 16);
            std::copy_n(chunk.biomes.begin() + static_cast<std::ptrdiff_t>(source), 16,
                        snapshot.biomes.begin() + static_cast<std::ptrdiff_t>(destination));
        }
    }
    return snapshot;
}

std::vector<ServerWorld::DirtyChunkSnapshot> ServerWorld::createDirtySnapshots() const {
    std::lock_guard<std::mutex> lock(chunksMutex_);
    std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> chunksByRegion;
    for (const auto& [coordinates, version] : dirtyChunks_) {
        (void)version;
        chunksByRegion[{floorDivChunk(coordinates.first), floorDivChunk(coordinates.second)}]
            .push_back(coordinates);
    }

    std::vector<DirtyChunkSnapshot> snapshots;
    snapshots.reserve(chunksByRegion.size());
    for (const auto& [region, coordinates] : chunksByRegion) {
        int minChunkX = coordinates.front().first;
        int maxChunkX = minChunkX;
        int minChunkZ = coordinates.front().second;
        int maxChunkZ = minChunkZ;
        for (const auto& [chunkX, chunkZ] : coordinates) {
            minChunkX = std::min(minChunkX, chunkX);
            maxChunkX = std::max(maxChunkX, chunkX);
            minChunkZ = std::min(minChunkZ, chunkZ);
            maxChunkZ = std::max(maxChunkZ, chunkZ);
        }

        DirtyChunkSnapshot result;
        auto& snapshot = result.snapshot;
        snapshot.originX = minChunkX * 16;
        snapshot.originZ = minChunkZ * 16;
        snapshot.minY = 0;
        snapshot.width = (maxChunkX - minChunkX + 1) * 16;
        snapshot.depth = (maxChunkZ - minChunkZ + 1) * 16;
        snapshot.height = 256;
        snapshot.blocks.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth * snapshot.height, 0);
        snapshot.biomes.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth, 0);
        snapshot.loadedChunks.assign(static_cast<std::size_t>(snapshot.width / 16) *
                                     (snapshot.depth / 16), 0);

        for (const auto& chunkCoordinates : coordinates) {
            const auto chunk = chunks_.find(chunkCoordinates);
            if (chunk == chunks_.end()) continue;
            const int offsetChunkX = chunkCoordinates.first - minChunkX;
            const int offsetChunkZ = chunkCoordinates.second - minChunkZ;
            const std::size_t chunkIndex = static_cast<std::size_t>(offsetChunkZ) *
                (snapshot.width / 16) + offsetChunkX;
            snapshot.loadedChunks[chunkIndex] = 1;
            result.chunkVersions[chunkCoordinates] = dirtyChunks_.at(chunkCoordinates);
            for (int y = 0; y < 256; ++y) {
                for (int z = 0; z < 16; ++z) {
                    const std::size_t source = (static_cast<std::size_t>(y) * 16 + z) * 16;
                    const std::size_t destination = (static_cast<std::size_t>(y) * snapshot.depth +
                        static_cast<std::size_t>(offsetChunkZ * 16 + z)) * snapshot.width +
                        static_cast<std::size_t>(offsetChunkX * 16);
                    std::copy_n(chunk->second.blocks.begin() + static_cast<std::ptrdiff_t>(source), 16,
                                snapshot.blocks.begin() + static_cast<std::ptrdiff_t>(destination));
                }
            }
            for (int z = 0; z < 16; ++z) {
                const std::size_t source = static_cast<std::size_t>(z) * 16;
                const std::size_t destination = static_cast<std::size_t>(offsetChunkZ * 16 + z) *
                    snapshot.width + static_cast<std::size_t>(offsetChunkX * 16);
                std::copy_n(chunk->second.biomes.begin() + static_cast<std::ptrdiff_t>(source), 16,
                            snapshot.biomes.begin() + static_cast<std::ptrdiff_t>(destination));
            }
        }
        if (!result.chunkVersions.empty()) snapshots.push_back(std::move(result));
        (void)region;
    }
    return snapshots;
}

void ServerWorld::acknowledgeSavedChunks(
    const std::map<std::pair<int, int>, std::uint64_t>& versions) {
    std::lock_guard<std::mutex> lock(chunksMutex_);
    for (const auto& [coordinates, version] : versions) {
        const auto dirty = dirtyChunks_.find(coordinates);
        if (dirty != dirtyChunks_.end() && dirty->second == version) dirtyChunks_.erase(dirty);
    }
}

ServerWorld::ChunkData* ServerWorld::findChunkLocked(int chunkX, int chunkZ) {
    const auto iterator = chunks_.find({chunkX, chunkZ});
    return iterator == chunks_.end() ? nullptr : &iterator->second;
}

ServerWorld::ChunkData ServerWorld::makeChunkData(int chunkX, int chunkZ) const {
    ChunkData data;
    data.blocks = ::world::ChunkSerializer::generateBlockVolume(
        seed_, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
    data.biomes = ::world::ChunkSerializer::generateBiomeMap(
        seed_, chunkX * 16, chunkZ * 16, 16, 16);
    return data;
}

void ServerWorld::ensureChunk(int chunkX, int chunkZ) {
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        if (chunks_.find({chunkX, chunkZ}) != chunks_.end()) return;
    }
    ChunkData data = makeChunkData(chunkX, chunkZ);
    std::lock_guard<std::mutex> lock(chunksMutex_);
    chunks_.try_emplace({chunkX, chunkZ}, std::move(data));
}

// ============================================================
// Water flow — block-state levels like Java's water:
//   level 0 = source, 1..7 = flowing (distance from source),
//   level 8 = falling. Levels are stored as variant block ids that
//   share the "minecraft:water" name, so rendering/collision treat
//   them identically.
// ============================================================
namespace {

std::uint16_t waterIds_[9];   // [0]=source .. [7]=flow7, [8]=falling
bool waterIdsReady_ = false;

void ensureWaterIds() {
    if (waterIdsReady_) return;
    waterIdsReady_ = true;
    waterIds_[0] = static_cast<std::uint16_t>(block::Blocks::getId("minecraft:water"));
    for (int i = 1; i <= 7; ++i)
        waterIds_[i] = static_cast<std::uint16_t>(
            block::Blocks::registerVariant("minecraft:water", false, true));
    waterIds_[8] = static_cast<std::uint16_t>(
        block::Blocks::registerVariant("minecraft:water", false, true));
}

// Returns the water level (0..8) for a block id, or -1 if not water.
int waterLevelOf(std::uint16_t id) {
    ensureWaterIds();
    for (int i = 0; i <= 8; ++i)
        if (waterIds_[i] == id) return i;
    return -1;
}

} // namespace

void ServerWorld::updateWaterAround(int x, int y, int z) {
    ensureWaterIds();
    // Fast path: nothing water-related nearby.
    bool nearWater = waterLevelOf(getBlock(x, y, z)) >= 0;
    if (!nearWater) {
        for (int dy = -1; dy <= 1 && !nearWater; ++dy)
            for (int dz = -1; dz <= 1 && !nearWater; ++dz)
                for (int dx = -1; dx <= 1; ++dx)
                    if (waterLevelOf(getBlock(x + dx, y + dy, z + dz)) >= 0) {
                        nearWater = true;
                        break;
                    }
    }
    if (!nearWater) return;

    auto canReplace = [this](int bx, int by, int bz) {
        if (by < 0 || by >= 256) return false;
        const std::uint16_t id = getBlock(bx, by, bz);
        return id == 0 || (!block::Blocks::fromRawId(id).solid && waterLevelOf(id) < 0);
    };
    auto isWater = [this](int bx, int by, int bz) {
        return by >= 0 && by < 256 && waterLevelOf(getBlock(bx, by, bz)) >= 0;
    };

    struct Node { int x, y, z; };
    std::queue<Node> queue;
    std::unordered_set<std::uint64_t> visited;
    auto push = [&](int bx, int by, int bz) {
        const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(bx)) << 32)
            ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(bz)) << 16)
            ^ static_cast<std::uint32_t>(by);
        if (visited.insert(key).second) queue.push({bx, by, bz});
    };
    // Seed with every water cell in the 3x3x3 neighbourhood of the edit.
    for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                if (isWater(x + dx, y + dy, z + dz)) push(x + dx, y + dy, z + dz);

    // Pass 1 — spread: each water cell feeds replaceable neighbours.
    int processed = 0;
    while (!queue.empty() && processed++ < 4096) {
        const Node c = queue.front();
        queue.pop();
        const int lvl = waterLevelOf(getBlock(c.x, c.y, c.z));
        if (lvl < 0) continue;
        static const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
        for (const auto& d : dirs) {
            const int nx = c.x + d[0], ny = c.y, nz = c.z + d[1];
            if (!canReplace(nx, ny, nz)) continue;
            int nl = lvl >= 8 ? 8 : std::min(7, lvl + 1);
            // Water falling onto air becomes falling water (level 8).
            if (canReplace(nx, ny - 1, nz) && nl < 8) nl = 8;
            const std::uint16_t cur = getBlock(nx, ny, nz);
            if (waterLevelOf(cur) != nl) {
                setBlockRaw(nx, ny, nz, waterIds_[nl]);
                push(nx, ny, nz);
            }
        }
        // Flow downward into air below.
        if (canReplace(c.x, c.y - 1, c.z)) {
            const int nl = lvl == 0 ? 8 : std::min(8, lvl + 1);
            setBlockRaw(c.x, c.y - 1, c.z, waterIds_[nl]);
            push(c.x, c.y - 1, c.z);
        }
    }

    // Pass 2 — drain: water cells with no lower-level supplier and no water
    // below lose their supply and are removed (Java's fluid ticks do the
    // same when the source is broken).
    for (int pass = 0; pass < 8; ++pass) {
        bool changed = false;
        for (const auto& key : visited) {
            const int by = static_cast<int>(key & 0xFFFFu);
            const int bx = static_cast<int>((key >> 32) & 0xFFFFFFFFu);
            const int bz = static_cast<int>((key >> 16) & 0xFFFFu);
            const int lvl = waterLevelOf(getBlock(bx, by, bz));
            if (lvl <= 0) continue; // sources never drain
            // Keep if any neighbour has a lower level (upstream supply) or
            // the cell below is water (falling column continues downward).
            bool supplied = isWater(bx, by - 1, bz);
            if (!supplied) {
                static const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (const auto& d : dirs) {
                    const int nl = waterLevelOf(getBlock(bx + d[0], by, bz + d[1]));
                    if (nl >= 0 && nl < lvl) { supplied = true; break; }
                }
            }
            if (!supplied) {
                setBlockRaw(bx, by, bz, 0);
                changed = true;
            }
        }
        if (!changed) break;
    }
}

} // namespace server::world
