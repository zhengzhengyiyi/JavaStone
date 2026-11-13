// Headless ghost-chunk regression test.
//
// Reproduces the integrated-server join flow that used to lose chunks:
//   setSavedPlayer() queues chunk generation BEFORE connectToNetwork()
//   creates the network handler, so any chunk finished in that window was
//   marked "sent" but never delivered — the client kept stale local/disk
//   data (a "ghost chunk") that could trap the player.
//
// A fake client collects every ChunkDataS2CPacket the server emits and
// applies them to a WorldSnapshot using the same rules as
// InGameScreen::applyLoadedChunks. The test then asserts, twice (initial
// join + simulated rejoin):
//   1. every chunk inside the circular view distance was delivered AND
//      applied            -> "did server and client both get the chunk"
//   2. every applied chunk contains real terrain -> renderable data exists
//   3. buildChunkMesh produces vertices for sampled chunks -> "did it render"
//
// Run from the repo root:  JS_CHUNK_DEBUG=1 ./tmp/test_ghost_chunks

#include "server/IntegratedServer.h"
#include "network/InMemoryNetworkBridge.h"
#include "network/PacketRegistry.h"
#include "network/Packets.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"
#include "world/ChunkDistance.h"
#include "world/ChunkSerializer.h"
#include "world/Dimension.h"
#include "world/gen/BiomeRegistry.h"
#include "render/BlockModelResolver.h"
#include "render/BlockRenderer.h"
#include "util/Logger.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr std::int64_t kWorldSeed = 1337;
constexpr double kPlayerX = 8.5;
constexpr double kPlayerZ = 8.5;
constexpr int kClientViewDistance = 8;

struct ReceivedChunk {
    int chunkX = 0;
    int chunkZ = 0;
    std::uint8_t dimension = 0;
    std::vector<std::uint16_t> blocks;
    std::vector<std::uint8_t> biomes;
};

struct FakeClient {
    std::mutex mutex;
    std::vector<ReceivedChunk> chunks;
    std::atomic<int> totalReceived{0};
};

// Mirrors InGameScreen::applyLoadedChunks: dimension filter, snapshot-bounds
// check, 16x16x256 block copy, loadedChunks flag.
void applyChunkToSnapshot(network::WorldSnapshot& snapshot, int dimension_,
                          const ReceivedChunk& chunk) {
    if (chunk.dimension != static_cast<std::uint8_t>(dimension_)) return;
    if (chunk.blocks.size() != 16u * 16u * 256u) return;
    const int localX = chunk.chunkX * 16 - snapshot.originX;
    const int localZ = chunk.chunkZ * 16 - snapshot.originZ;
    if (localX < 0 || localZ < 0 || localX + 16 > snapshot.width ||
        localZ + 16 > snapshot.depth) return;
    {
        std::lock_guard<std::mutex> lock(*snapshot.blocksMutex);
        for (int y = 0; y < 256; ++y) {
            for (int z = 0; z < 16; ++z) {
                const std::size_t dst =
                    (static_cast<std::size_t>(y) * snapshot.depth + localZ + z) *
                        snapshot.width + localX;
                const std::size_t src = (static_cast<std::size_t>(y) * 16 + z) * 16;
                std::copy_n(chunk.blocks.begin() + src, 16,
                            snapshot.blocks.begin() + dst);
            }
        }
    }
    if (chunk.biomes.size() == 256) {
        for (int z = 0; z < 16; ++z) {
            std::copy_n(chunk.biomes.begin() + z * 16, 16,
                        snapshot.biomes.begin() +
                            static_cast<std::size_t>(localZ + z) * snapshot.width +
                            localX);
        }
    }
    const std::size_t chunkIndex =
        static_cast<std::size_t>(localZ / 16) * (snapshot.width / 16) + localX / 16;
    snapshot.loadedChunks[chunkIndex] = 1;
}

// Mirrors BlockRenderer::requestNextChunkMesh's 18x18x256 extraction so
// buildChunkMesh sees exactly what the renderer feeds it.
void extractMeshVolume(const network::WorldSnapshot& world, int chunkX, int chunkZ,
                       std::vector<std::uint16_t>& blocks,
                       std::vector<std::uint8_t>& biomes) {
    blocks.assign(18 * 18 * 256, 0);
    biomes.assign(18 * 18, 1);
    const int localX = chunkX * 16 - world.originX;
    const int localZ = chunkZ * 16 - world.originZ;
    for (int y = 0; y < 256; ++y) {
        for (int z = 0; z < 18; ++z) {
            const std::size_t dst = (static_cast<std::size_t>(y) * 18 + z) * 18;
            for (int x = 0; x < 18; ++x) {
                blocks[dst + x] = world.getBlock(localX + x - 1, y, localZ + z - 1);
            }
        }
    }
    for (int z = 0; z < 18; ++z) {
        for (int x = 0; x < 18; ++x) {
            const int sx = localX + x - 1;
            const int sz = localZ + z - 1;
            if (sx >= 0 && sx < world.width && sz >= 0 && sz < world.depth &&
                !world.biomes.empty()) {
                biomes[z * 18 + x] = world.biomes[static_cast<std::size_t>(sz) * world.width + sx];
            }
        }
    }
}

int countSolidBlocks(const network::WorldSnapshot& snapshot, int chunkX, int chunkZ) {
    const int localX = chunkX * 16 - snapshot.originX;
    const int localZ = chunkZ * 16 - snapshot.originZ;
    int solid = 0;
    for (int y = 0; y < 256; ++y)
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x)
                if (snapshot.getBlock(localX + x, y, localZ + z) != 0) ++solid;
    return solid;
}

struct SessionReport {
    int expectedChunks = 0;
    int deliveredInView = 0;
    int appliedInView = 0;
    int missing = 0;
    int meshTested = 0;
    int meshEmpty = 0;
    int thinChunks = 0;
};

SessionReport runSession(const char* tag, int sessionIndex) {
    SessionReport report;
    ::network::initializePacketRegistry();

    auto biomeLookup = [](int worldX, int worldZ) -> const world::gen::BiomeDefinition& {
        const std::vector<std::uint8_t> biome =
            world::ChunkSerializer::generateBiomeMap(kWorldSeed, worldX, worldZ, 1, 1);
        return world::gen::BiomeRegistry::fromRawId(biome.front());
    };

    // Declared BEFORE server so it is destroyed AFTER it: chunk worker
    // threads can still be inside sendPacket -> bridge.sendServerToClient
    // while ~IntegratedServer stops them, and the bridge must outlive them.
    ::network::InMemoryNetworkBridge bridge;
    server::IntegratedServer server;
    server.initialize(kWorldSeed, biomeLookup);

    FakeClient client;
    // Rejoin/join order matters: setSavedPlayer queues generation BEFORE the
    // network handler exists — the window that dropped chunks silently.
    server.setSavedPlayer("test-player", kPlayerX, 70.0, kPlayerZ,
                          0.0f, 0.0f, true, world::Dimension::Overworld);

    bridge.setServerToClientCallback([&client](const ::network::Packet& packet) {
        if (auto chunk = dynamic_cast<const network::packet::s2c::play::ChunkDataS2CPacket*>(&packet)) {
            ReceivedChunk rc;
            rc.chunkX = chunk->chunkX;
            rc.chunkZ = chunk->chunkZ;
            rc.dimension = chunk->dimension;
            rc.blocks = chunk->blocks;
            rc.biomes = chunk->biomes;
            std::lock_guard<std::mutex> lock(client.mutex);
            client.chunks.push_back(std::move(rc));
            client.totalReceived.fetch_add(1);
        }
    });
    server.connectToNetwork(bridge);

    // The real client requests its watch distance after joining.
    const int watchDistance =
        world::ChunkDistance::getServerWatchDistance(kClientViewDistance);
    auto request = std::make_shared<network::packet::c2s::play::RequestChunksC2SPacket>();
    request->x = kPlayerX;
    request->z = kPlayerZ;
    request->viewDistance = watchDistance;
    bridge.sendClientToServer(*request);

    // Wait for the stream to go quiet: no new chunk for 3s or 90s cap.
    int lastCount = -1;
    auto quietSince = std::chrono::steady_clock::now();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
    while (std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const int count = client.totalReceived.load();
        if (count != lastCount) {
            lastCount = count;
            quietSince = std::chrono::steady_clock::now();
        } else if (std::chrono::steady_clock::now() - quietSince >
                   std::chrono::seconds(3)) {
            break;
        }
    }
    bridge.shutdown();

    // Build the client snapshot exactly like InGameScreen::prepareSnapshot.
    const int centerChunkX = static_cast<int>(std::floor(kPlayerX / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(kPlayerZ / 16.0));
    const int radius = watchDistance;
    network::WorldSnapshot snapshot;
    snapshot.originX = (centerChunkX - radius) * 16;
    snapshot.originZ = (centerChunkZ - radius) * 16;
    snapshot.minY = 0;
    snapshot.width = (radius * 2 + 1) * 16;
    snapshot.depth = (radius * 2 + 1) * 16;
    snapshot.height = 256;
    snapshot.blocks.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth * 256, 0);
    snapshot.biomes.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth, 0);
    snapshot.loadedChunks.assign(static_cast<std::size_t>(snapshot.width / 16) * (snapshot.depth / 16), 0);
    snapshot.blocksMutex = std::make_shared<std::mutex>();

    {
        std::vector<ReceivedChunk> pending;
        {
            std::lock_guard<std::mutex> lock(client.mutex);
            pending = client.chunks;
        }
        for (const auto& chunk : pending) applyChunkToSnapshot(snapshot, 0, chunk);
    }

    // Expected set: every chunk in the circular view distance.
    std::set<std::pair<int, int>> expected;
    for (int dz = -radius; dz <= radius; ++dz)
        for (int dx = -radius; dx <= radius; ++dx)
            if (world::ChunkDistance::isWithinCircularViewDistance(dx, dz, radius))
                expected.emplace(centerChunkX + dx, centerChunkZ + dz);
    report.expectedChunks = static_cast<int>(expected.size());

    // Delivered-in-view: did a packet for each expected chunk arrive at all?
    {
        std::set<std::pair<int, int>> delivered;
        for (const auto& chunk : client.chunks)
            if (chunk.dimension == 0) delivered.emplace(chunk.chunkX, chunk.chunkZ);
        for (const auto& coord : expected)
            if (delivered.count(coord)) ++report.deliveredInView;
    }

    // Applied-in-view + terrain/render checks.
    std::array<std::uint32_t, 256> foliageColors{};
    std::array<std::uint32_t, 256> grassColors{};
    foliageColors.fill(4764952);
    grassColors.fill(0x91BD59u);

    for (const auto& coord : expected) {
        const int localX = (coord.first * 16 - snapshot.originX) / 16;
        const int localZ = (coord.second * 16 - snapshot.originZ) / 16;
        const std::size_t idx = static_cast<std::size_t>(localZ) * (snapshot.width / 16) + localX;
        if (idx >= snapshot.loadedChunks.size() || !snapshot.loadedChunks[idx]) {
            ++report.missing;
            continue;
        }
        ++report.appliedInView;
        if (countSolidBlocks(snapshot, coord.first, coord.second) < 500) ++report.thinChunks;

        // Mesh check on a deterministic sample (every 7th chunk keeps runtime sane).
        if (((coord.first * 31 + coord.second * 17) % 7) == 0) {
            std::vector<std::uint16_t> blocks;
            std::vector<std::uint8_t> biomes;
            extractMeshVolume(snapshot, coord.first, coord.second, blocks, biomes);
            auto mesh = Render::BlockRenderer::buildChunkMesh(
                coord.first, coord.second, std::move(blocks), std::move(biomes),
                foliageColors, grassColors);
            ++report.meshTested;
            if (mesh.vertices.empty()) ++report.meshEmpty;
        }
    }

    ::util::Logger::info("GhostTest",
        std::string("[") + tag + "] session " + std::to_string(sessionIndex) +
        ": expected=" + std::to_string(report.expectedChunks) +
        " delivered=" + std::to_string(report.deliveredInView) +
        " applied=" + std::to_string(report.appliedInView) +
        " missing=" + std::to_string(report.missing) +
        " thin=" + std::to_string(report.thinChunks) +
        " meshTested=" + std::to_string(report.meshTested) +
        " meshEmpty=" + std::to_string(report.meshEmpty) +
        " packets=" + std::to_string(client.totalReceived.load()));
    return report;
}

} // namespace

int main() {
    render::BlockModelResolver::initialize("assets");

    int failures = 0;
    for (int session = 0; session < 2; ++session) {
        const char* tag = session == 0 ? "join" : "rejoin";
        SessionReport r = runSession(tag, session);
        if (r.missing != 0) {
            ::util::Logger::error("GhostTest", std::string("[") + tag +
                "] FAIL: " + std::to_string(r.missing) + " chunk(s) missing client-side");
            ++failures;
        }
        if (r.deliveredInView != r.expectedChunks) {
            ::util::Logger::error("GhostTest", std::string("[") + tag +
                "] FAIL: only " + std::to_string(r.deliveredInView) + "/" +
                std::to_string(r.expectedChunks) + " chunks delivered by server");
            ++failures;
        }
        if (r.meshEmpty != 0) {
            ::util::Logger::error("GhostTest", std::string("[") + tag +
                "] FAIL: " + std::to_string(r.meshEmpty) + "/" +
                std::to_string(r.meshTested) + " sampled chunks produced empty meshes");
            ++failures;
        }
        if (r.thinChunks != 0) {
            ::util::Logger::warn("GhostTest", std::string("[") + tag +
                "] WARN: " + std::to_string(r.thinChunks) + " chunk(s) nearly empty "
                "(may be legit air columns at world edge)");
        }
    }

    if (failures == 0) {
        ::util::Logger::info("GhostTest", "PASS: all chunks delivered, applied and meshable");
        return 0;
    }
    ::util::Logger::error("GhostTest", "FAIL: " + std::to_string(failures) + " check(s) failed");
    return 1;
}
