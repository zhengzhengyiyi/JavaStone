#include "server/world/ChunkManager.h"

#include "block/BlockClass.h"
#include "block/Blocks.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace server::world {
namespace {

int floorDivChunk(int value) {
    return value >= 0 ? value / 32 : (value - 31) / 32;
}

// floorDiv for arbitrary positive divisor (scheduleFluidsInChunk's
// neighbor math needs it for negative world coords too).
int floorDiv(int value, int divisor) {
    int q = value / divisor;
    if (value % divisor < 0) --q;
    return q;
}

}

ChunkManager::ChunkManager(std::int64_t seed, ::world::Dimension dimension)
    : dimension_(dimension), seed_(seed) {}

bool ChunkManager::isPortalBlockId(std::uint16_t blockId) {
    return block::Blocks::fromRawId(blockId).name == "minecraft:nether_portal";
}

std::vector<std::array<int, 3>> ChunkManager::portalBlocksNear(
        int x, int y, int z, int maxDistance) const {
    std::vector<std::array<int, 3>> result;
    std::lock_guard<std::mutex> lock(chunksMutex_);
    for (const auto& pos : portalBlocks_) {
        const int dx = pos[0] - x, dy = pos[1] - y, dz = pos[2] - z;
        if (dx * dx + dy * dy + dz * dz <= maxDistance * maxDistance)
            result.push_back(pos);
    }
    return result;
}

void ChunkManager::indexPortalBlocksInChunk(const ChunkData& chunk,
                                            int chunkX, int chunkZ) {
    // Drop stale entries for this chunk, then record every portal cell.
    const int x0 = chunkX * 16, z0 = chunkZ * 16;
    for (auto it = portalBlocks_.begin(); it != portalBlocks_.end();) {
        if (it->at(0) >= x0 && it->at(0) < x0 + 16 &&
            it->at(2) >= z0 && it->at(2) < z0 + 16) {
            it = portalBlocks_.erase(it);
        } else {
            ++it;
        }
    }
    for (int y = 0; y < 256; ++y) {
        for (int lz = 0; lz < 16; ++lz) {
            for (int lx = 0; lx < 16; ++lx) {
                if (isPortalBlockId(chunk.blocks[(static_cast<std::size_t>(y) * 16 + lz) * 16 + lx])) {
                    portalBlocks_.insert({x0 + lx, y, z0 + lz});
                }
            }
        }
    }
}

bool ChunkManager::generateChunk(int chunkX, int chunkZ,
                                 std::vector<std::uint16_t>& blocks,
                                 std::vector<std::uint8_t>& biomes) {
    bool selfGenerated = false;
    const ChunkData* chunk = acquireChunkData(chunkX, chunkZ, &selfGenerated);
    if (!chunk) return false;
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        blocks = chunk->blocks;
        biomes = chunk->biomes;
    }
    // wasCached: true unless THIS call personally ran the load/generate —
    // chunks produced by a concurrent caller are already authoritative
    // in memory, so the streamer callback can skip its disk re-check.
    return !selfGenerated;
}

std::uint16_t ChunkManager::getBlock(int x, int y, int z) {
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

bool ChunkManager::getBlockIfLoaded(int x, int y, int z, std::uint16_t& out) {
    if (y < 0 || y >= 256) return false;
    const int chunkX = static_cast<int>(std::floor(x / 16.0));
    const int chunkZ = static_cast<int>(std::floor(z / 16.0));
    const int localX = x - chunkX * 16;
    const int localZ = z - chunkZ * 16;
    const std::size_t index = (static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX;
    std::lock_guard<std::mutex> lock(chunksMutex_);
    const ChunkData* chunk = findChunkLocked(chunkX, chunkZ);
    if (!chunk) return false;
    out = chunk->blocks[index];
    return true;
}

bool ChunkManager::isChunkLoaded(int chunkX, int chunkZ) {
    std::lock_guard<std::mutex> lock(chunksMutex_);
    return findChunkLocked(chunkX, chunkZ) != nullptr;
}

bool ChunkManager::containsBlockName(const std::string& name,
                                     int x0, int y0, int z0,
                                     int x1, int y1, int z1) {
    if (x1 < x0 || y1 < y0 || z1 < z0) return false;
    const int cx0 = static_cast<int>(std::floor(x0 / 16.0));
    const int cx1 = static_cast<int>(std::floor(x1 / 16.0));
    const int cz0 = static_cast<int>(std::floor(z0 / 16.0));
    const int cz1 = static_cast<int>(std::floor(z1 / 16.0));
    const int cy0 = std::max(0, y0);
    const int cy1 = std::min(255, y1);
    if (cy1 < cy0) return false;
    std::lock_guard<std::mutex> lock(chunksMutex_);
    for (int cx = cx0; cx <= cx1; ++cx) {
        for (int cz = cz0; cz <= cz1; ++cz) {
            ChunkData* chunk = findChunkLocked(cx, cz);
            if (!chunk) continue;
            const int lx0 = std::max(x0 - cx * 16, 0);
            const int lx1 = std::min(x1 - cx * 16, 15);
            const int lz0 = std::max(z0 - cz * 16, 0);
            const int lz1 = std::min(z1 - cz * 16, 15);
            for (int y = cy0; y <= cy1; ++y) {
                for (int lz = lz0; lz <= lz1; ++lz) {
                    for (int lx = lx0; lx <= lx1; ++lx) {
                        const std::size_t index =
                            (static_cast<std::size_t>(y) * 16 + lz) * 16 + lx;
                        if (block::Blocks::fromRawId(chunk->blocks[index]).name ==
                            name)
                            return true;
                    }
                }
            }
        }
    }
    return false;
}

void ChunkManager::setChunkData(int chunkX, int chunkZ,
                                std::vector<std::uint16_t> blocks,
                                std::vector<std::uint8_t> biomes) {
    if (blocks.size() != 16u * 16u * 256u || biomes.size() != 16u * 16u) return;
    ChunkData data;
    data.blocks = std::move(blocks);
    data.biomes = std::move(biomes);
    // Server-supplied chunk data is authoritative (disk merge already
    // applied upstream): store it clean — not dirty — and index portals.
    storeChunk(chunkX, chunkZ, std::move(data), true, true);
}

bool ChunkManager::setBlockRaw(int x, int y, int z, std::uint16_t blockId) {
    if (y < 0 || y >= 256) return false;
    const int chunkX = static_cast<int>(std::floor(x / 16.0));
    const int chunkZ = static_cast<int>(std::floor(z / 16.0));
    const int localX = x - chunkX * 16;
    const int localZ = z - chunkZ * 16;
    const std::size_t index = (static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX;
    // Writes the cell and records the change. Caller must hold chunksMutex_.
    auto writeBlock = [&](ChunkData& chunk) -> bool {
        std::uint16_t& currentBlock = chunk.blocks[index];
        // No change -> report false so fluid spread doesn't retrigger
        // neighbor notifications (and reschedule) every tick forever.
        if (currentBlock == blockId) return false;
        if (isPortalBlockId(currentBlock))
            portalBlocks_.erase({x, y, z});
        currentBlock = blockId;
        if (isPortalBlockId(blockId))
            portalBlocks_.insert({x, y, z});
        dirtyChunks_[{chunkX, chunkZ}] = ++chunkRevision_;
        {
            std::lock_guard<std::mutex> changeLock(blockChangeMutex_);
            pendingBlockChanges_.push_back({x, y, z, blockId});
        }
        return true;
    };
    bool changed = false;
    bool chunkMissing = false;
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        if (ChunkData* chunk = findChunkLocked(chunkX, chunkZ)) {
            changed = writeBlock(*chunk);
        } else {
            chunkMissing = true;
        }
    }
    if (chunkMissing) {
        ensureChunk(chunkX, chunkZ);
        std::lock_guard<std::mutex> lock(chunksMutex_);
        if (ChunkData* chunk = findChunkLocked(chunkX, chunkZ))
            changed = writeBlock(*chunk);
    }
    if (changed && onBlockWritten_) onBlockWritten_(x, y, z, blockId);
    return changed;
}

bool ChunkManager::collides(const Math::Box& box) {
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
    return collidesLocked(box);
}

bool ChunkManager::collidesIfLoaded(const Math::Box& box) {
    // Never generates: chunks not in memory are passable, matching the
    // fluid-tick rule that simulation reads must not trigger worldgen.
    std::lock_guard<std::mutex> lock(chunksMutex_);
    return collidesLocked(box);
}

bool ChunkManager::collidesLocked(const Math::Box& box) {
    const int minX = static_cast<int>(std::floor(box.x1 + 1.0e-7));
    const int minY = static_cast<int>(std::floor(box.y1 + 1.0e-7));
    const int minZ = static_cast<int>(std::floor(box.z1 + 1.0e-7));
    const int maxX = static_cast<int>(std::floor(box.x2 - 1.0e-7));
    const int maxY = static_cast<int>(std::floor(box.y2 - 1.0e-7));
    const int maxZ = static_cast<int>(std::floor(box.z2 - 1.0e-7));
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
                // Java OutlineShape/VoxelShape collision: stairs, slabs,
                // fences, bars, doors and end portal frames are partial;
                // air family, fluids, plants and open doors have none.
                const auto& shapes = block::Blocks::collisionShapes(blockId);
                if (shapes.empty()) continue;
                for (const auto& s : shapes) {
                    if (box.intersects(x + s[0], y + s[1], z + s[2],
                                       x + s[3], y + s[4], z + s[5]))
                        return true;
                }
            }
        }
    }
    return false;
}

std::optional<::network::WorldSnapshot> ChunkManager::createSnapshot() const {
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

std::vector<ChunkManager::DirtyChunkSnapshot> ChunkManager::createDirtySnapshots() const {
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

void ChunkManager::acknowledgeSavedChunks(
    const std::map<std::pair<int, int>, std::uint64_t>& versions) {
    std::lock_guard<std::mutex> lock(chunksMutex_);
    for (const auto& [coordinates, version] : versions) {
        const auto dirty = dirtyChunks_.find(coordinates);
        if (dirty != dirtyChunks_.end() && dirty->second == version) dirtyChunks_.erase(dirty);
    }
}

ChunkManager::ChunkData* ChunkManager::findChunkLocked(int chunkX, int chunkZ) {
    const auto iterator = chunks_.find({chunkX, chunkZ});
    return iterator == chunks_.end() ? nullptr : &iterator->second;
}

const ChunkManager::ChunkData* ChunkManager::findChunkLocked(int chunkX, int chunkZ) const {
    const auto iterator = chunks_.find({chunkX, chunkZ});
    return iterator == chunks_.end() ? nullptr : &iterator->second;
}

ChunkManager::ChunkData ChunkManager::makeChunkData(int chunkX, int chunkZ) const {
    ChunkData data;
    if (dimension_ == ::world::Dimension::Nether) {
        data.blocks = ::world::ChunkSerializer::generateNetherBlockVolume(
            seed_, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
        data.biomes = ::world::ChunkSerializer::generateNetherBiomeMap(
            seed_, chunkX * 16, chunkZ * 16, 16, 16);
    } else if (dimension_ == ::world::Dimension::End) {
        data.blocks = ::world::ChunkSerializer::generateEndBlockVolume(
            seed_, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
        data.biomes = ::world::ChunkSerializer::generateEndBiomeMap(
            seed_, chunkX * 16, chunkZ * 16, 16, 16);
    } else {
        data.blocks = ::world::ChunkSerializer::generateBlockVolume(
            seed_, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
        data.biomes = ::world::ChunkSerializer::generateBiomeMap(
            seed_, chunkX * 16, chunkZ * 16, 16, 16);
    }
    return data;
}

ChunkManager::ChunkData ChunkManager::loadOrGenerateChunkData(
        int chunkX, int chunkZ, bool& fromDisk) {
    ChunkData data;
    if (diskChunkLoader_ &&
        diskChunkLoader_(chunkX, chunkZ, data.blocks, data.biomes) &&
        data.blocks.size() == 16u * 16u * 256u &&
        data.biomes.size() == 16u * 16u) {
        fromDisk = true;
        return data;
    }
    fromDisk = false;
    return makeChunkData(chunkX, chunkZ);
}

void ChunkManager::ensureChunk(int chunkX, int chunkZ) {
    // Runs on the dedicated server thread (or animal/autosave threads for
    // AI/fluid queries) — never the render thread, since C2S packets are
    // dispatched asynchronously by InMemoryNetworkBridge. Like Java's
    // ServerWorld, a cache miss lazily loads saved terrain or generates
    // it; the stall lands on the server tick, not on FPS. Concurrent
    // callers share one generation via acquireChunkData's ticket.
    acquireChunkData(chunkX, chunkZ);
}

void ChunkManager::storeChunk(int chunkX, int chunkZ, ChunkData data,
                              bool fromDisk, bool clearDirty) {
    // Caller-visible insert shared by every chunk-entry path. The portal
    // index and the fluid-scheduling callback both run under
    // chunksMutex_, matching the old inline code's lock contract.
    ChunkInsertedCallback inserted;
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        auto [iterator, insertedNow] =
            chunks_.try_emplace(std::make_pair(chunkX, chunkZ), std::move(data));
        if (!insertedNow && clearDirty) {
            // setChunkData can replace an existing chunk; worldgen never
            // reaches here twice (acquireChunkData re-checks first).
            iterator->second = std::move(data);
        }
        ChunkData& stored = iterator->second;
        if (fromDisk || clearDirty) {
            indexPortalBlocksInChunk(stored, chunkX, chunkZ);
        }
        if (clearDirty) dirtyChunks_.erase({chunkX, chunkZ});
        if (onChunkInserted_) inserted = onChunkInserted_;
        if (inserted) {
            // Neighbor lookup reads chunks_ directly — safe because the
            // callback contract guarantees chunksMutex_ is held.
            NeighborBlockLookup lookup =
                [this](int wx, int wy, int wz) -> std::optional<std::uint16_t> {
                    if (wy < 0 || wy >= 256) return std::nullopt;
                    const int ncx = floorDiv(wx, 16);
                    const int ncz = floorDiv(wz, 16);
                    const auto it = chunks_.find({ncx, ncz});
                    if (it == chunks_.end()) return std::nullopt;
                    const int lx = wx - ncx * 16;
                    const int lz = wz - ncz * 16;
                    return it->second.blocks[
                        (static_cast<std::size_t>(wy) * 16 + lz) * 16 + lx];
                };
            inserted(chunkX, chunkZ, stored, lookup);
        }
    }
}

const ChunkManager::ChunkData* ChunkManager::acquireChunkData(
        int chunkX, int chunkZ, bool* selfGenerated) {
    if (selfGenerated) *selfGenerated = false;
    const auto key = std::make_pair(chunkX, chunkZ);
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(chunksMutex_);
            if (const ChunkData* chunk = findChunkLocked(chunkX, chunkZ))
                return chunk;
        }
        std::shared_ptr<ChunkGenTicket> ticket;
        bool generator = false;
        {
            std::lock_guard<std::mutex> lock(chunkGenMutex_);
            auto [it, inserted] = chunkGenTickets_.try_emplace(
                key, std::make_shared<ChunkGenTicket>());
            ticket = it->second;
            generator = inserted;
        }
        if (!generator) {
            std::unique_lock<std::mutex> ticketLock(ticket->mutex);
            ticket->ready.wait(ticketLock, [&] { return ticket->done; });
            continue;  // chunk present now — or generator failed, retry
        }
        try {
            // Re-check: the chunk may have been inserted between our
            // chunks_ probe and the ticket creation above.
            {
                std::lock_guard<std::mutex> lock(chunksMutex_);
                if (const ChunkData* chunk = findChunkLocked(chunkX, chunkZ)) {
                    {
                        std::lock_guard<std::mutex> ticketLock(ticket->mutex);
                        ticket->done = true;
                    }
                    ticket->ready.notify_all();
                    {
                        std::lock_guard<std::mutex> genLock(chunkGenMutex_);
                        chunkGenTickets_.erase(key);
                    }
                    return chunk;
                }
            }
            // Cache miss: prefer saved terrain over fresh generation so
            // player edits survive every access path.
            bool fromDisk = false;
            ChunkData data = loadOrGenerateChunkData(chunkX, chunkZ, fromDisk);
            storeChunk(chunkX, chunkZ, std::move(data), fromDisk, false);
        } catch (...) {
            // Never leave waiters parked on a dead ticket.
            {
                std::lock_guard<std::mutex> ticketLock(ticket->mutex);
                ticket->done = true;
            }
            ticket->ready.notify_all();
            {
                std::lock_guard<std::mutex> genLock(chunkGenMutex_);
                chunkGenTickets_.erase(key);
            }
            throw;
        }
        {
            std::lock_guard<std::mutex> ticketLock(ticket->mutex);
            ticket->done = true;
        }
        ticket->ready.notify_all();
        {
            std::lock_guard<std::mutex> genLock(chunkGenMutex_);
            chunkGenTickets_.erase(key);
        }
        if (selfGenerated) *selfGenerated = true;
        // Loop back and return the now-stored chunk.
    }
}

std::vector<ChunkManager::BlockChange> ChunkManager::drainBlockChanges() {
    std::vector<BlockChange> changes;
    {
        std::lock_guard<std::mutex> lock(blockChangeMutex_);
        changes.swap(pendingBlockChanges_);
    }
    return changes;
}

} // namespace server::world
