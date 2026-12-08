#include "server/world/ServerWorld.h"
#include "block/BlockClass.h"
#include "block/Blocks.h"
#include "world/ChunkSerializer.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_set>

namespace server::world {
namespace {

int floorDivChunk(int value) {
    return value >= 0 ? value / 32 : (value - 31) / 32;
}

}

ServerWorld::ServerWorld(std::int64_t seed, ::world::Dimension dimension)
    : seed_(seed), dimension_(dimension) {
    // ChunkGenerator will be implemented later
}

bool ServerWorld::isPortalBlockId(std::uint16_t blockId) {
    return block::Blocks::fromRawId(blockId).name == "minecraft:nether_portal";
}

std::vector<std::array<int, 3>> ServerWorld::portalBlocksNear(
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

void ServerWorld::indexPortalBlocksInChunk(const ChunkData& chunk, int chunkX, int chunkZ) {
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

bool ServerWorld::generateChunk(int chunkX, int chunkZ,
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

bool ServerWorld::getBlockIfLoaded(int x, int y, int z, std::uint16_t& out) {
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

bool ServerWorld::containsBlockName(const std::string& name,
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

bool ServerWorld::setBlock(int x, int y, int z, std::uint16_t blockId) {
    const bool changed = setBlockRaw(x, y, z, blockId);
    if (changed) {
        {
            std::lock_guard<std::mutex> lock(redstoneNotifyMutex_);
            pendingRedstoneNotifies_.push_back({x, y, z});
        }
        notifyFluidNeighbors(x, y, z);
        // Java GrassPathBlock/FarmlandBlock.getStateForNeighborUpdate:
        // when the block above changes to a solid material, the path
        // schedules a tick that reverts it to dirt.
        if (y > 0) {
            const std::uint16_t below = getBlock(x, y - 1, z);
            if (below != 0) {
                const std::string& belowName =
                    block::Blocks::fromRawId(below).name;
                if (belowName == "minecraft:grass_path" ||
                    belowName == "minecraft:dirt_path" ||
                    belowName == "minecraft:farmland") {
                    const auto& aboveDef = block::Blocks::fromRawId(blockId);
                    const bool fenceGate =
                        aboveDef.name.size() > 12 &&
                        aboveDef.name.compare(aboveDef.name.size() - 12, 12,
                                               "fence_gate") == 0;
                    if (aboveDef.solid && !fenceGate)
                        scheduleBlockTick(x, y - 1, z, 1);
                }
            }
        }
    }
    return changed;
}

bool ServerWorld::setBlockRaw(int x, int y, int z, std::uint16_t blockId) {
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
    if (changed) afterBlockChangePortalCheck(x, y, z, blockId);
    return changed;
}

namespace {

// Maps portal-plane coordinates (w = spanning axis, y = height,
// t = thin axis) back to world coordinates for the given plane axis.
inline void portalPlanePos(char axis, int w, int y, int t,
                           int& x, int& yy, int& z) {
    if (axis == 'x') { x = w; yy = y; z = t; }
    else             { x = t; yy = y; z = w; }
}

// Bounds the structure scan like Java's NetherPortalSizer (21) with
// headroom for hand-built larger portals.
constexpr int kPortalScanLimit = 32;

} // namespace

bool ServerWorld::portalPlaneBounds(int px, int py, int pz, char axis,
                                    PortalPlaneBounds& out) {
    const int w0 = axis == 'x' ? px : pz;
    const int t0 = axis == 'x' ? pz : px;
    auto isPortalCell = [&](int w, int y, int t) {
        int x, yy, z;
        portalPlanePos(axis, w, y, t, x, yy, z);
        return isPortalBlockId(getBlock(x, yy, z));
    };
    if (!isPortalCell(w0, py, t0)) return false;
    out.t = t0;
    out.wMin = out.wMax = w0;
    out.yMin = out.yMax = py;
    while (out.wMin - 1 >= w0 - kPortalScanLimit &&
           isPortalCell(out.wMin - 1, py, t0)) --out.wMin;
    while (out.wMax + 1 <= w0 + kPortalScanLimit &&
           isPortalCell(out.wMax + 1, py, t0)) ++out.wMax;
    while (out.yMin - 1 >= py - kPortalScanLimit &&
           isPortalCell(w0, out.yMin - 1, t0)) --out.yMin;
    while (out.yMax + 1 <= py + kPortalScanLimit &&
           isPortalCell(w0, out.yMax + 1, t0)) ++out.yMax;
    return true;
}

bool ServerWorld::portalPlaneIntact(int px, int py, int pz, char axis) {
    PortalPlaneBounds b;
    if (!portalPlaneBounds(px, py, pz, axis, b)) return true;
    auto cellId = [&](int w, int y, int t) {
        int x, yy, z;
        portalPlanePos(axis, w, y, t, x, yy, z);
        return getBlock(x, yy, z);
    };
    // Every cell inside the rectangle must still be a portal block —
    // a hole means the structure is broken (Java counts
    // foundPortalBlocks == width * height).
    for (int w = b.wMin; w <= b.wMax; ++w)
        for (int y = b.yMin; y <= b.yMax; ++y)
            if (!isPortalBlockId(cellId(w, y, b.t))) return false;
    // The one-block border must be obsidian on all four sides. Corner
    // cells are not required (matches the relaxed ignition rule — a
    // minimal portal frame is the 10 non-corner obsidian blocks).
    auto isObsidian = [&](int w, int y, int t) {
        return block::Blocks::fromRawId(cellId(w, y, t)).name ==
               "minecraft:obsidian";
    };
    for (int y = b.yMin; y <= b.yMax; ++y)
        if (!isObsidian(b.wMin - 1, y, b.t) || !isObsidian(b.wMax + 1, y, b.t))
            return false;
    for (int w = b.wMin; w <= b.wMax; ++w)
        if (!isObsidian(w, b.yMin - 1, b.t) || !isObsidian(w, b.yMax + 1, b.t))
            return false;
    return true;
}

void ServerWorld::clearPortalPlane(const PortalPlaneBounds& bounds, char axis) {
    for (int w = bounds.wMin; w <= bounds.wMax; ++w) {
        for (int y = bounds.yMin; y <= bounds.yMax; ++y) {
            int x, yy, z;
            portalPlanePos(axis, w, y, bounds.t, x, yy, z);
            if (isPortalBlockId(getBlock(x, yy, z)))
                setBlockRaw(x, yy, z,
                            static_cast<std::uint16_t>(block::BlockId::AIR));
        }
    }
}

void ServerWorld::afterBlockChangePortalCheck(int x, int y, int z,
                                              std::uint16_t newBlockId) {
    // Portal cells being (re)placed never trigger validation — Java only
    // revalidates on neighbor updates from non-portal blocks.
    if (isPortalBlockId(newBlockId)) return;
    static const int kOffsets[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const auto& o : kOffsets) {
        const int nx = x + o[0], ny = y + o[1], nz = z + o[2];
        const std::uint16_t nid = getBlock(nx, ny, nz);
        if (!isPortalBlockId(nid)) continue;
        // The cell's axis prop names its plane; legacy base-id portals
        // (no props) try both planes like Java's createAreaHelper.
        const std::string key = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(nid));
        if (key == "axis=x" || key == "axis=z") {
            const char axis = key.back();
            if (portalPlaneIntact(nx, ny, nz, axis)) continue;
            PortalPlaneBounds b;
            if (portalPlaneBounds(nx, ny, nz, axis, b)) clearPortalPlane(b, axis);
        } else {
            const bool okX = portalPlaneIntact(nx, ny, nz, 'x');
            const bool okZ = portalPlaneIntact(nx, ny, nz, 'z');
            if (okX || okZ) continue;
            PortalPlaneBounds bx, bz;
            if (portalPlaneBounds(nx, ny, nz, 'x', bx)) clearPortalPlane(bx, 'x');
            if (portalPlaneBounds(nx, ny, nz, 'z', bz)) clearPortalPlane(bz, 'z');
        }
    }
}

std::vector<ServerWorld::BlockChange> ServerWorld::drainBlockChanges() {
    std::vector<BlockChange> changes;
    {
        std::lock_guard<std::mutex> lock(blockChangeMutex_);
        changes.swap(pendingBlockChanges_);
    }
    return changes;
}

std::vector<ServerWorld::FluidPos> ServerWorld::drainRedstoneNotifies() {
    std::vector<FluidPos> out;
    {
        std::lock_guard<std::mutex> lock(redstoneNotifyMutex_);
        out.swap(pendingRedstoneNotifies_);
    }
    return out;
}

void ServerWorld::setChunkData(int chunkX, int chunkZ, std::vector<std::uint16_t> blocks,
                               std::vector<std::uint8_t> biomes) {
    if (blocks.size() != 16u * 16u * 256u || biomes.size() != 16u * 16u) return;
    {
        std::lock_guard<std::mutex> lock(chunksMutex_);
        ChunkData& chunk = chunks_[{chunkX, chunkZ}];
        chunk.blocks = std::move(blocks);
        chunk.biomes = std::move(biomes);
        dirtyChunks_.erase({chunkX, chunkZ});
        indexPortalBlocksInChunk(chunk, chunkX, chunkZ);
        scheduleFluidsInChunk(chunk, chunkX, chunkZ);
    }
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

ServerWorld::ChunkData ServerWorld::loadOrGenerateChunkData(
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

void ServerWorld::ensureChunk(int chunkX, int chunkZ) {
    // Runs on the dedicated server thread (or animal/autosave threads for
    // AI/fluid queries) — never the render thread, since C2S packets are
    // dispatched asynchronously by InMemoryNetworkBridge. Like Java's
    // ServerWorld, a cache miss lazily loads saved terrain or generates
    // it; the stall lands on the server tick, not on FPS. Concurrent
    // callers share one generation via acquireChunkData's ticket.
    acquireChunkData(chunkX, chunkZ);
}

const ServerWorld::ChunkData* ServerWorld::acquireChunkData(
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
            {
                std::lock_guard<std::mutex> lock(chunksMutex_);
                auto [iterator, inserted] =
                    chunks_.try_emplace(key, std::move(data));
                // Fresh terrain can contain fluids (springs, carved
                // water) — schedule their ticks like setChunkData does.
                if (inserted) {
                    scheduleFluidsInChunk(iterator->second, chunkX, chunkZ);
                    if (fromDisk)
                        indexPortalBlocksInChunk(iterator->second, chunkX, chunkZ);
                }
            }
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

// ============================================================
// Fluid ticks — port of net.minecraft.fluid.BaseFluid /
// WaterFluid / LavaFluid scheduled ticks plus FluidBlock's
// lava/water reaction. Fluids are stored as block ids: water and
// lava each have 9 variants ([0]=source, [1..7]=flow distance
// from the source, [8]=falling) registered lazily, mirroring
// Java's FluidState (still / flowing LEVEL / FALLING).
// ============================================================
namespace {

constexpr int kFluidNone = 0;
constexpr int kFluidWater = 1;
constexpr int kFluidLava = 2;

// Horizontal directions used by the fluid spread code.
constexpr int kHorizontal[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

std::uint16_t waterIds_[9];  // [0]=source .. [7]=flow7, [8]=falling
std::uint16_t lavaIds_[9];
std::once_flag fluidIdsOnce_;

// Fluid level variants are registered as real block states (FluidBlock's
// level/falling properties) so chunk NBT round-trips them by name+props
// instead of collapsing every variant to the source block.
std::uint16_t fluidStateId(const char* name, int level, bool falling) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, {
        {"level", std::to_string(level)},
        {"falling", falling ? "true" : "false"},
    }));
}

void ensureFluidIds() {
    std::call_once(fluidIdsOnce_, [] {
    // Index 0 = still source — the base registry id IS the default
    // (still) state, like Java's default blockstate; levels 1..7 and
    // falling are registered as block-state variants so chunk NBT
    // round-trips them by name+props.
    waterIds_[0] = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:water").id);
    if (waterIds_[0] == 0) waterIds_[0] = 0xFFFF;
    for (int i = 1; i <= 7; ++i)
        waterIds_[i] = fluidStateId("minecraft:water", 8 - i, false);
    waterIds_[8] = fluidStateId("minecraft:water", 8, true);
    lavaIds_[0] = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:lava").id);
    // A failed name lookup yields id 0 (air); storing it would make every
    // air cell sample as a still source of that fluid.
    if (lavaIds_[0] == 0) lavaIds_[0] = 0xFFFF;
    for (int i = 1; i <= 7; ++i)
        lavaIds_[i] = fluidStateId("minecraft:lava", 8 - i, false);
    lavaIds_[8] = fluidStateId("minecraft:lava", 8, true);
    });
}

// Java FluidState equivalent. `level` uses Java's semantics: still
// fluids are level 8, flowing fluids 1..7 (higher = closer to a
// source), falling fluids level 8 + falling flag.
struct FluidSample {
    int kind = kFluidNone;
    bool still = false;
    int level = 0;
    bool falling = false;
    bool operator==(const FluidSample& other) const {
        return kind == other.kind && still == other.still &&
               level == other.level && falling == other.falling;
    }
};

int storedLevelOf(std::uint16_t id, int kind) {
    ensureFluidIds();
    const std::uint16_t* ids = kind == kFluidWater ? waterIds_ : lavaIds_;
    for (int i = 0; i <= 8; ++i)
        if (ids[i] == id) return i;
    return -1;
}

// Returns the water level index (0..8) for a block id, or -1 if not water.
int waterLevelOf(std::uint16_t id) { return storedLevelOf(id, kFluidWater); }
int lavaLevelOf(std::uint16_t id) { return storedLevelOf(id, kFluidLava); }

// Stored index -> FluidSample. Index 0 = source(still), 1..7 = flowing
// at the given distance from the source, 8 = falling.
FluidSample sampleFluid(std::uint16_t id) {
    if (const int l = waterLevelOf(id); l >= 0) {
        if (l == 0) return {kFluidWater, true, 8, false};
        if (l == 8) return {kFluidWater, false, 8, true};
        return {kFluidWater, false, 8 - l, false};
    }
    if (const int l = lavaLevelOf(id); l >= 0) {
        if (l == 0) return {kFluidLava, true, 8, false};
        if (l == 8) return {kFluidLava, false, 8, true};
        return {kFluidLava, false, 8 - l, false};
    }
    return {};
}

// FluidSample -> stored block id (the inverse of sampleFluid).
std::uint16_t blockForFluid(const FluidSample& s) {
    if (s.kind == kFluidNone) return 0;
    ensureFluidIds();
    const std::uint16_t* ids = s.kind == kFluidWater ? waterIds_ : lavaIds_;
    int index = s.still ? 0 : (s.falling ? 8 : 8 - s.level);
    index = std::clamp(index, 0, 8);
    return ids[index];
}

FluidSample sampleFluidAt(server::world::ServerWorld& w, int x, int y, int z) {
    return sampleFluid(w.getBlock(x, y, z));
}

// Per-kind constants from WaterFluid/LavaFluid (overworld dimension).
struct FluidParams {
    bool infinite;      // WaterFluid.isInfinite
    int decrease;       // getLevelDecreasePerBlock
    int maxSpread;      // method_15733 — max horizontal spread distance
    int tickRate;       // getTickRate (game ticks)
};
const FluidParams& paramsFor(int kind) {
    static const FluidParams kWater{true, 1, 4, 5};
    static const FluidParams kLava{false, 2, 2, 30};
    return kind == kFluidWater ? kWater : kLava;
}

std::string fluidBlockName(std::uint16_t id) {
    return block::Blocks::fromRawId(id).name;
}

// receivesFlow approximation: Java compares collision shapes across the
// shared face; a full opaque cube blocks flow while anything else
// (air, plants, torches, other fluids) lets it through.
bool receivesFlowTo(server::world::ServerWorld& w, int x, int y, int z) {
    return !block::Blocks::fromRawId(w.getBlock(x, y, z)).solid;
}

// BaseFluid.canFill — the target cell's block may be replaced by fluid.
bool fluidCanEnterAt(server::world::ServerWorld& w, int x, int y, int z) {
    const std::uint16_t id = w.getBlock(x, y, z);
    if (id == 0) return true;  // Material.AIR allows movement
    return block::fluidCanEnter(fluidBlockName(id));
}
bool fluidCanEnterAtId(std::uint16_t id) {
    if (id == 0) return true;
    return block::fluidCanEnter(fluidBlockName(id));
}

// FluidState.getHeight — 1.0 when the same fluid sits above, else
// level/9 (BaseFluid.method_20784).
float fluidHeight(server::world::ServerWorld& w, int x, int y, int z,
                  const FluidSample& s) {
    if (sampleFluidAt(w, x, y + 1, z).kind == s.kind) return 1.0f;
    return static_cast<float>(s.level) / 9.0f;
}

// Fluid.canBeReplacedWith — may `target`'s fluid be displaced by `newKind`
// flowing in through `downward`?
bool canBeReplacedWith(server::world::ServerWorld& w, int x, int y, int z,
                       const FluidSample& target, bool downward, int newKind) {
    if (target.kind == kFluidNone) return true;                  // EmptyFluid
    if (target.kind == kFluidWater)
        return downward && newKind != kFluidWater;               // WaterFluid
    if (target.kind == kFluidLava)
        return fluidHeight(w, x, y, z, target) >= 0.44444445f &&
               newKind == kFluidWater;                           // LavaFluid
    return false;
}

// BaseFluid.getUpdatedState — the fluid state this kind would have at
// (x,y,z) given its neighbours.
FluidSample getUpdatedFluidState(server::world::ServerWorld& w, int x, int y,
                                 int z, int kind) {
    const FluidParams& p = paramsFor(kind);
    int maxLevel = 0;
    int stillCount = 0;
    for (const auto& d : kHorizontal) {
        const int nx = x + d[0], nz = z + d[1];
        const FluidSample ns = sampleFluidAt(w, nx, y, nz);
        if (ns.kind != kind) continue;
        if (!receivesFlowTo(w, nx, y, nz)) continue;
        if (ns.still) ++stillCount;
        maxLevel = std::max(maxLevel, ns.level);
    }
    // Infinite fluids (water) reform a source when fed by >= 2 adjacent
    // sources and backed by a solid block or another source below.
    if (p.infinite && stillCount >= 2) {
        const std::uint16_t belowId = w.getBlock(x, y - 1, z);
        const FluidSample below = sampleFluid(belowId);
        if (block::materialIsSolid(fluidBlockName(belowId)) ||
            (below.kind == kind && below.still))
            return {kind, true, 8, false};
    }
    // Fluid of the same kind directly above -> falling state.
    const FluidSample above = sampleFluidAt(w, x, y + 1, z);
    if (above.kind == kind && receivesFlowTo(w, x, y + 1, z))
        return {kind, false, 8, true};
    const int k = maxLevel - p.decrease;
    if (k <= 0) return {};
    return {kind, false, k, false};
}

// method_15736 — can the fluid at (x,y,z) drain down into the cell below?
bool canDrainDown(server::world::ServerWorld& w, int x, int y, int z, int kind) {
    if (!receivesFlowTo(w, x, y - 1, z)) return false;
    if (sampleFluidAt(w, x, y - 1, z).kind == kind) return true;
    return fluidCanEnterAt(w, x, y - 1, z);
}

// canFlowThrough — a horizontal neighbour cell the spread may enter.
bool canFlowThrough(server::world::ServerWorld& w, int x, int y, int z, int kind) {
    const FluidSample target = sampleFluidAt(w, x, y, z);
    if (target.kind == kind && target.still) return false;  // isMatchingAndStill
    if (!receivesFlowTo(w, x, y, z)) return false;
    return fluidCanEnterAt(w, x, y, z);
}

// BaseFluid.method_15742 — BFS "spread cost" from (x,y,z): the minimum
// horizontal distance before the flow can drain downward, capped by the
// fluid's maxSpread. `excludeDir` prevents immediate backtracking.
int spreadCost(server::world::ServerWorld& w, int x, int y, int z,
               int excludeDir, int depth, int kind) {
    const FluidParams& p = paramsFor(kind);
    int best = 1000;
    for (int dir = 0; dir < 4; ++dir) {
        if (dir == excludeDir) continue;
        const int nx = x + kHorizontal[dir][0];
        const int nz = z + kHorizontal[dir][1];
        if (!canFlowThrough(w, nx, y, nz, kind)) continue;
        if (canDrainDown(w, nx, y, nz, kind)) return depth;
        if (depth >= p.maxSpread) continue;
        const int cost = spreadCost(w, nx, y, nz, dir ^ 1, depth + 1, kind);
        if (cost < best) best = cost;
    }
    return best;
}

struct SpreadEntry {
    int dir;
    FluidSample state;
};

// BaseFluid.getSpread — for each horizontal direction compute the fluid
// state the neighbour would take and keep only directions with the
// minimum spread cost.
std::vector<SpreadEntry> getSpread(server::world::ServerWorld& w, int x, int y,
                                   int z, int kind) {
    int bestCost = 1000;
    std::vector<SpreadEntry> out;
    for (int dir = 0; dir < 4; ++dir) {
        const int nx = x + kHorizontal[dir][0];
        const int nz = z + kHorizontal[dir][1];
        const FluidSample nActual = sampleFluidAt(w, nx, y, nz);
        const FluidSample nUpdated = getUpdatedFluidState(w, nx, y, nz, kind);
        // canFlowThrough for the spread target.
        if (nActual.kind == kind && nActual.still) continue;
        if (!receivesFlowTo(w, nx, y, nz)) continue;
        if (!fluidCanEnterAt(w, nx, y, nz)) continue;
        const int cost = canDrainDown(w, nx, y, nz, kind)
            ? 0 : spreadCost(w, nx, y, nz, dir ^ 1, 1, kind);
        if (cost < bestCost) {
            out.clear();
            bestCost = cost;
        }
        if (cost <= bestCost) out.push_back({dir, nUpdated});
    }
    return out;
}

// BaseFluid.canFlow — may `kind` flow into the target cell?
bool canFlow(server::world::ServerWorld& w, int tx, int ty, int tz,
             std::uint16_t targetId, const FluidSample& targetFluid,
             int newKind, bool downward) {
    if (!canBeReplacedWith(w, tx, ty, tz, targetFluid, downward, newKind))
        return false;
    if (!receivesFlowTo(w, tx, ty, tz)) return false;
    return fluidCanEnterAtId(targetId);
}

// BaseFluid.flow — write the fluid state into the target cell, with
// LavaFluid's override: lava flowing down into a water block creates
// stone instead of displacing the water.
void fluidFlowInto(server::world::ServerWorld& w, int x, int y, int z,
                   bool downward, const FluidSample& s) {
    if (s.kind == kFluidLava && downward &&
        sampleFluidAt(w, x, y, z).kind == kFluidWater) {
        w.setBlock(x, y, z, static_cast<std::uint16_t>(block::BlockId::STONE));
        return;
    }
    w.setBlock(x, y, z, blockForFluid(s));
}

// BaseFluid.method_15740 — count horizontal neighbours that are still
// sources of the same fluid.
int countStillNeighbors(server::world::ServerWorld& w, int x, int y, int z,
                        int kind) {
    int count = 0;
    for (const auto& d : kHorizontal) {
        const FluidSample ns = sampleFluidAt(w, x + d[0], y, z + d[1]);
        if (ns.kind == kind && ns.still) ++count;
    }
    return count;
}

// BaseFluid.method_15744 — spread horizontally at level-1 (or level 7
// when falling) into every minimal-cost direction.
void fluidSpreadHorizontal(server::world::ServerWorld& w, int x, int y, int z,
                           const FluidSample& state) {
    const FluidParams& p = paramsFor(state.kind);
    int level = state.level - p.decrease;
    if (state.falling) level = 7;
    if (level <= 0) return;
    for (const auto& entry : getSpread(w, x, y, z, state.kind)) {
        const int nx = x + kHorizontal[entry.dir][0];
        const int nz = z + kHorizontal[entry.dir][1];
        const std::uint16_t targetId = w.getBlock(nx, y, nz);
        const FluidSample target = sampleFluid(targetId);
        if (!canFlow(w, nx, y, nz, targetId, target, entry.state.kind, false))
            continue;
        fluidFlowInto(w, nx, y, nz, false, entry.state);
    }
}

// BaseFluid.tryFlow — attempt downward flow first; if the cell cannot
// drain downward (or is a source / cannot fall), spread horizontally.
void fluidTryFlow(server::world::ServerWorld& w, int x, int y, int z,
                  const FluidSample& state) {
    if (state.kind == kFluidNone) return;
    const int kind = state.kind;
    const FluidSample belowComputed =
        getUpdatedFluidState(w, x, y - 1, z, kind);
    const std::uint16_t belowId = w.getBlock(x, y - 1, z);
    const FluidSample belowActual = sampleFluid(belowId);
    if (canFlow(w, x, y - 1, z, belowId, belowActual, belowComputed.kind, true)) {
        fluidFlowInto(w, x, y - 1, z, true, belowComputed);
        if (countStillNeighbors(w, x, y, z, kind) >= 3)
            fluidSpreadHorizontal(w, x, y, z, state);
    } else if (state.still || !canDrainDown(w, x, y, z, kind)) {
        fluidSpreadHorizontal(w, x, y, z, state);
    }
}

// FluidBlock.receiveNeighborFluids — a lava block with water in any
// non-down face neighbour becomes obsidian (still) or cobblestone
// (flowing lava at height >= 0.444). Java iterates Direction.values()
// skipping DOWN only: water diagonally adjacent or directly below does
// NOT trigger the reaction (below is handled by the flow->stone path).
// Returns true when it reacted.
bool lavaWaterReaction(server::world::ServerWorld& w, int x, int y, int z,
                       const FluidSample& lava) {
    static const int kFaces[5][3] = {
        {0, 1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
    bool found = false;
    for (const auto& d : kFaces) {
        if (sampleFluidAt(w, x + d[0], y + d[1], z + d[2]).kind ==
            kFluidWater) {
            found = true;
            break;
        }
    }
    if (!found) return false;
    if (lava.still) {
        w.setBlock(x, y, z,
            static_cast<std::uint16_t>(
                block::Blocks::fromName("minecraft:obsidian").id));
        return true;
    }
    if (fluidHeight(w, x, y, z, lava) >= 0.44444445f) {
        w.setBlock(x, y, z,
            static_cast<std::uint16_t>(block::BlockId::COBBLESTONE));
        return true;
    }
    return false;
}

} // namespace

void ServerWorld::scheduleFluidTick(int x, int y, int z, int delayTicks) {
    ensureFluidIds();
    const FluidPos pos{x, y, z};
    std::lock_guard<std::mutex> lock(fluidMutex_);
    const int due = static_cast<int>(fluidTickCounter_ + delayTicks);
    const auto it = fluidTickDue_.find(pos);
    if (it != fluidTickDue_.end() && it->second <= due) return;
    fluidTickDue_[pos] = due;
    fluidTickQueue_.push({due, pos});
}

std::optional<ServerWorld::RaycastHit> ServerWorld::raycastBlock(
    double x, double y, double z, float yaw, float pitch, double maxDistance,
    bool sourceFluidsOnly) {
    if (maxDistance < 0.0) return std::nullopt;
    const double yawRad = yaw * (3.14159265358979323846 / 180.0);
    const double pitchRad = pitch * (3.14159265358979323846 / 180.0);
    double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    double dirY = -std::sin(pitchRad);
    double dirZ = std::cos(yawRad) * std::cos(pitchRad);
    const double length = std::sqrt(dirX * dirX + dirY * dirY + dirZ * dirZ);
    if (length == 0.0) return std::nullopt;
    dirX /= length;
    dirY /= length;
    dirZ /= length;

    int blockX = static_cast<int>(std::floor(x));
    int blockY = static_cast<int>(std::floor(y));
    int blockZ = static_cast<int>(std::floor(z));
    const int stepX = (dirX > 0.0) - (dirX < 0.0);
    const int stepY = (dirY > 0.0) - (dirY < 0.0);
    const int stepZ = (dirZ > 0.0) - (dirZ < 0.0);
    const double deltaX = stepX == 0 ? INFINITY : std::abs(1.0 / dirX);
    const double deltaY = stepY == 0 ? INFINITY : std::abs(1.0 / dirY);
    const double deltaZ = stepZ == 0 ? INFINITY : std::abs(1.0 / dirZ);
    double nextX = stepX > 0 ? (blockX + 1.0 - x) * deltaX :
                   stepX < 0 ? (x - blockX) * deltaX : INFINITY;
    double nextY = stepY > 0 ? (blockY + 1.0 - y) * deltaY :
                   stepY < 0 ? (y - blockY) * deltaY : INFINITY;
    double nextZ = stepZ > 0 ? (blockZ + 1.0 - z) * deltaZ :
                   stepZ < 0 ? (z - blockZ) * deltaZ : INFINITY;

    double distance = 0.0;
    int enteredSide = 0; // Math::Direction ordinal
    ensureFluidIds();
    while (distance <= maxDistance) {
        const std::uint16_t id = getBlock(blockX, blockY, blockZ);
        bool hittable = id != 0;
        if (hittable) {
            const auto& def = block::Blocks::fromRawId(id);
            // Air-family blocks have no outline shape in Java — raycasts
            // pass through them (stronghold interiors are cave_air).
            if (def.name == "minecraft:air" || def.name == "minecraft:cave_air" ||
                def.name == "minecraft:void_air")
                hittable = false;
        }
        if (hittable) {
            const FluidSample fluid = sampleFluid(id);
            if (fluid.kind != kFluidNone) {
                // NONE: fluids are never hit. SOURCE_ONLY: only still
                // fluid blocks count (bucket pickup), flowing is skipped.
                hittable = sourceFluidsOnly && fluid.still;
            }
        }
        if (hittable) return RaycastHit{blockX, blockY, blockZ, enteredSide};

        if (nextX <= nextY && nextX <= nextZ) {
            distance = nextX;
            if (distance > maxDistance) break;
            blockX += stepX;
            nextX += deltaX;
            enteredSide = stepX > 0 ? 4 : 5; // WEST : EAST
        } else if (nextY <= nextZ) {
            distance = nextY;
            if (distance > maxDistance) break;
            blockY += stepY;
            nextY += deltaY;
            enteredSide = stepY > 0 ? 0 : 1; // DOWN : UP
        } else {
            distance = nextZ;
            if (distance > maxDistance) break;
            blockZ += stepZ;
            nextZ += deltaZ;
            enteredSide = stepZ > 0 ? 2 : 3; // NORTH : SOUTH
        }
    }
    return std::nullopt;
}

void ServerWorld::setFluidTickCenter(double x, double z) {
    fluidCenterX_ = x;
    fluidCenterZ_ = z;
}

void ServerWorld::tickFluids() {
    ensureFluidIds();
    constexpr int maxProcessed = 512;
    constexpr int maxPops = 4096;
    constexpr int radiusChunks = 12;
    const int centerCX = static_cast<int>(std::floor(fluidCenterX_ / 16.0));
    const int centerCZ = static_cast<int>(std::floor(fluidCenterZ_ / 16.0));
    int pops = 0;
    std::vector<FluidPos> work;
    std::vector<std::pair<int, FluidPos>> deferred;
    {
        std::lock_guard<std::mutex> lock(fluidMutex_);
        ++fluidTickCounter_;
        while (!fluidTickQueue_.empty() && work.size() < maxProcessed &&
               pops++ < maxPops) {
            const auto top = fluidTickQueue_.top();
            // Min-heap by due tick: once the earliest entry is in the
            // future, everything behind it is too. Without this check
            // every scheduled tick ran on the very next tick, making
            // water/lava flow instantly instead of on their 5/30-tick
            // schedule.
            if (top.first > static_cast<int>(fluidTickCounter_)) break;
            fluidTickQueue_.pop();
            const auto it = fluidTickDue_.find(top.second);
            if (it == fluidTickDue_.end() || it->second != top.first) continue;
            const int cx = static_cast<int>(std::floor(top.second.x / 16.0));
            const int cz = static_cast<int>(std::floor(top.second.z / 16.0));
            if (std::abs(cx - centerCX) > radiusChunks ||
                std::abs(cz - centerCZ) > radiusChunks) {
                // Requeue with a future due: re-pushing the past due would
                // pop it again next tick and burn the pop budget forever.
                const int retry = static_cast<int>(fluidTickCounter_) + 40;
                fluidTickDue_[top.second] = retry;
                deferred.push_back({retry, top.second});
                continue;
            }
            fluidTickDue_.erase(it);
            work.push_back(top.second);
        }
        for (const auto& entry : deferred) fluidTickQueue_.push(entry);
    }
    // Run ticks outside fluidMutex_: handlers call setBlock ->
    // notifyFluidNeighbors -> scheduleFluidTick which takes the same lock.
    for (const auto& pos : work)
        onFluidScheduledTick(pos.x, pos.y, pos.z);
}

void ServerWorld::igniteFire(int x, int y, int z, int ticksLeft) {
    std::lock_guard<std::mutex> lock(fireMutex_);
    for (auto& fire : fires_) {
        if (fire.x == x && fire.y == y && fire.z == z) {
            fire.ticksLeft = std::max(fire.ticksLeft, ticksLeft);
            return;
        }
    }
    fires_.push_back({x, y, z, ticksLeft});
}

void ServerWorld::tickFires() {
    std::vector<FirePos> expired;
    {
        std::lock_guard<std::mutex> lock(fireMutex_);
        for (auto it = fires_.begin(); it != fires_.end();) {
            if (--it->ticksLeft <= 0) {
                expired.push_back(*it);
                it = fires_.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const auto& pos : expired) {
        const std::uint16_t current = getBlock(pos.x, pos.y, pos.z);
        if (block::Blocks::fromRawId(current).name == "minecraft:fire")
            setBlock(pos.x, pos.y, pos.z, 0);
    }
}

void ServerWorld::scheduleBlockTick(int x, int y, int z, int delayTicks) {
    const FluidPos pos{x, y, z};
    std::lock_guard<std::mutex> lock(blockTickMutex_);
    const int due = static_cast<int>(blockTickCounter_ + delayTicks);
    const auto it = blockTickDue_.find(pos);
    if (it != blockTickDue_.end() && it->second <= due) return;
    blockTickDue_[pos] = due;
    blockTickQueue_.push({due, pos});
}

void ServerWorld::tickBlockTicks() {
    std::vector<std::array<int, 3>> work;
    {
        std::lock_guard<std::mutex> lock(blockTickMutex_);
        ++blockTickCounter_;
        int pops = 0;
        while (!blockTickQueue_.empty() && work.size() < 256 &&
               pops++ < 2048) {
            const auto top = blockTickQueue_.top();
            // Min-heap by due tick: once the earliest entry is in the
            // future, everything behind it is too.
            if (top.first > static_cast<int>(blockTickCounter_)) break;
            blockTickQueue_.pop();
            const auto it = blockTickDue_.find(top.second);
            if (it == blockTickDue_.end() || it->second != top.first) continue;
            blockTickDue_.erase(it);
            work.push_back({top.second.x, top.second.y, top.second.z});
        }
    }
    for (const auto& pos : work)
        onBlockScheduledTick(pos[0], pos[1], pos[2]);
}

bool ServerWorld::pathCanPlaceAt(int x, int y, int z) {
    if (y + 1 >= 256) return true;
    const std::uint16_t above = getBlock(x, y + 1, z);
    if (above == 0) return true;
    const auto& def = block::Blocks::fromRawId(above);
    if (!def.solid) return true;
    return def.name.size() > 12 &&
           def.name.compare(def.name.size() - 12, 12, "fence_gate") == 0;
}

void ServerWorld::onBlockScheduledTick(int x, int y, int z) {
    const std::uint16_t id = getBlock(x, y, z);
    if (id == 0) return;
    const std::string& name = block::Blocks::fromRawId(id).name;
    const bool isGrassPath = name == "minecraft:grass_path" ||
                             name == "minecraft:dirt_path";
    const bool isFarmland = name == "minecraft:farmland";
    // FrostedIceBlock.onScheduledTick (frost walker melt): reverts to a
    // water source once its 60-120 tick lifetime expires.
    if (name == "minecraft:frosted_ice") {
        setBlock(x, y, z, static_cast<std::uint16_t>(
            block::Blocks::fromName("minecraft:water").id));
        return;
    }
    if (!isGrassPath && !isFarmland) return;
    // FarmlandBlock.onScheduledTick re-checks canPlaceAt before reverting
    // (its moisture/crop logic needs random ticks we don't run yet);
    // GrassPathBlock reverts unconditionally once scheduled.
    if (isFarmland && pathCanPlaceAt(x, y, z)) return;
    setBlock(x, y, z,
             static_cast<std::uint16_t>(block::BlockId::DIRT));
}

void ServerWorld::onFluidScheduledTick(int x, int y, int z) {
    FluidSample state = sampleFluidAt(*this, x, y, z);
    if (state.kind == kFluidNone) return;
    if (!state.still) {
        // BaseFluid.onScheduledTick — recompute the state; drain to air
        // when the supply is gone, update + reschedule when it changed.
        const FluidSample updated =
            getUpdatedFluidState(*this, x, y, z, state.kind);
        if (updated.kind == kFluidNone) {
            setBlock(x, y, z, 0);
            return;
        }
        if (!(updated == state)) {
            setBlock(x, y, z, blockForFluid(updated));
            // LavaFluid.getNextTickDelay — ticks 4x slower while the
            // level is still rising, unless either state is falling
            // (75% of the time).
            int delay = paramsFor(state.kind).tickRate;
            if (state.kind == kFluidLava && updated.level > state.level &&
                !state.falling && !updated.falling && (fluidRng_() & 3) != 0)
                delay *= 4;
            scheduleFluidTick(x, y, z, delay);
            state = updated;
        }
    }
    fluidTryFlow(*this, x, y, z, state);
}

void ServerWorld::notifyFluidNeighbors(int x, int y, int z) {
    ensureFluidIds();
    // Java queues neighbor updates instead of recursing. Fluid reactions
    // (lavaWaterReaction) call setBlock -> notifyFluidNeighbors again, so
    // process notifications through an explicit worklist: a large
    // lava/water boundary would otherwise recurse once per converted
    // cell and overflow the stack.
    {
        std::lock_guard<std::mutex> lock(fluidNotifyMutex_);
        fluidNotifyQueue_.push_back({x, y, z});
        if (fluidNotifyActive_) return;
        fluidNotifyActive_ = true;
    }
    for (;;) {
        std::array<int, 3> pos;
        {
            std::lock_guard<std::mutex> lock(fluidNotifyMutex_);
            if (fluidNotifyQueue_.empty()) {
                fluidNotifyActive_ = false;
                return;
            }
            pos = fluidNotifyQueue_.front();
            fluidNotifyQueue_.pop_front();
        }
        x = pos[0];
        y = pos[1];
        z = pos[2];
        // The edited cell itself plus its six neighbours: schedule ticks
        // for every fluid found (Java's FluidBlock.onBlockAdded /
        // neighborUpdate) and run the lava/water reaction on lava cells.
        for (int i = -1; i < 7; ++i) {
            int nx = x, ny = y, nz = z;
            if (i >= 0) {
                static const int kDirs[6][3] = {
                    {1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                    {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                nx += kDirs[i][0];
                ny += kDirs[i][1];
                nz += kDirs[i][2];
            }
            const FluidSample s = sampleFluidAt(*this, nx, ny, nz);
            if (s.kind == kFluidNone) continue;
            if (s.kind == kFluidLava && lavaWaterReaction(*this, nx, ny, nz, s))
                continue;
            scheduleFluidTick(nx, ny, nz, paramsFor(s.kind).tickRate);
        }
    }
}

void ServerWorld::scheduleFluidsInChunk(const ChunkData& chunk, int chunkX,
                                        int chunkZ) {
    // Java persists scheduled fluid ticks in chunk NBT; we reschedule
    // lazily on load so saved flowing water/lava re-settles (and level
    // variants flattened on save collapse back to the correct states).
    // Caller must hold chunksMutex_.
    //
    // Only fluids that can actually change get a tick: a cell needs one
    // when a flow-direction neighbour (below + 4 horizontal — fluids
    // never flow up) is in a not-yet-loaded chunk, or is a cell this
    // fluid could flow into — i.e. enterable and not already the same
    // fluid kind. The cell above is ignored: it is air for nearly every
    // surface fluid and would defeat the filter; same-kind-above only
    // affects the falling flag, which neighbor notifications re-check.
    // Ocean/river interiors (every neighbour the same fluid or solid)
    // stay out of the queue entirely; without this a single ocean chunk
    // schedules tens of thousands of inert ticks and starves the
    // 512-per-tick budget so nothing ever flows.
    constexpr std::uint16_t kUnknownChunk = 0xFFFFu;
    constexpr int kFlowDirs[5][3] = {
        {0, -1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };
    auto blockAtWorld = [&](int wx, int wy, int wz) -> std::uint16_t {
        if (wy < 0 || wy >= 256) return 0;
        const int ncx = floorDiv(wx, 16), ncz = floorDiv(wz, 16);
        const ChunkData* src = &chunk;
        if (ncx != chunkX || ncz != chunkZ) {
            const auto it = chunks_.find({ncx, ncz});
            if (it == chunks_.end()) return kUnknownChunk;
            src = &it->second;
        }
        const int lx = wx - ncx * 16, lz = wz - ncz * 16;
        return src->blocks[(static_cast<std::size_t>(wy) * 16 + lz) * 16 + lx];
    };
    for (int y = 0; y < 256; ++y) {
        for (int z = 0; z < 16; ++z) {
            for (int x = 0; x < 16; ++x) {
                const std::uint16_t id =
                    chunk.blocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                const FluidSample s = sampleFluid(id);
                if (s.kind == kFluidNone) continue;
                const int wx = chunkX * 16 + x, wz = chunkZ * 16 + z;
                bool needsTick = false;
                for (const auto& d : kFlowDirs) {
                    const std::uint16_t n =
                        blockAtWorld(wx + d[0], y + d[1], wz + d[2]);
                    if (n == kUnknownChunk) { needsTick = true; break; }
                    if (sampleFluid(n).kind == s.kind) continue;
                    if (fluidCanEnterAtId(n)) { needsTick = true; break; }
                }
                if (needsTick)
                    scheduleFluidTick(wx, y, wz, paramsFor(s.kind).tickRate);
            }
        }
    }
}

} // namespace server::world
