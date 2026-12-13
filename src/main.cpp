#include "client/MainArguments.h"
#include "client/MovementSimTest.h"
#include "util/CrashReport.h"
#include "util/JavastonePak.h"
#include "util/Logger.h"
#include "client/MinecraftClient.h"
#include "MinecraftVersion.h"
#include "network/packet/HandshakeC2SPacket.h"
#include "server/DedicatedServer.h"
#include "server/command/CommandSuggestion.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/StructureManager.h"
#include "world/structure/StructureRegistry.h"
#include "world/WorldSaveHandler.h"
#include "world/level/LevelProperties.h"
#include "world/level/storage/LevelStorageException.h"
#include "world/gen/BiomeRegistry.h"
#include "block/Blocks.h"

#include <csignal>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>

namespace {
// Lets Ctrl+C shut the dedicated server down cleanly.
server::DedicatedServer* g_dedicatedServer = nullptr;

void handleInterrupt(int) {
    if (g_dedicatedServer) g_dedicatedServer->stop();
}

std::optional<std::string> argValue(int argc, char* argv[], const std::string& flag) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        const std::string prefix = "--" + flag + "=";
        if (a.rfind(prefix, 0) == 0) return a.substr(prefix.size());
        if (a == "--" + flag) {
            if (i + 1 < argc) return std::string(argv[++i]);
            return std::string{};
        }
    }
    return std::nullopt;
}

bool hasFlag(int argc, char* argv[], const std::string& flag) {
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--" + flag) return true;
    }
    return false;
}

// Parses a seed argument: numeric if it parses, otherwise hashed from the
// string (matches how the client derives seeds from world names).
std::int64_t parseSeed(const std::string& text) {
    try {
        std::size_t parsed = 0;
        const long long value = std::stoll(text, &parsed);
        if (parsed == text.size()) return static_cast<std::int64_t>(value);
    } catch (...) {}
    std::int32_t hash = 0;
    for (unsigned char c : text) hash = hash * 31 + static_cast<std::int32_t>(c);
    return static_cast<std::int64_t>(hash);
}

int runDedicatedServer(int argc, char* argv[]) {
    server::DedicatedServer::Options options;
    if (auto v = argValue(argc, argv, "port")) options.port = std::atoi(v->c_str());
    if (options.port <= 0) options.port = 25565;
    if (auto v = argValue(argc, argv, "seed")) options.seed = parseSeed(*v);
    if (auto v = argValue(argc, argv, "worldName")) options.worldName = *v;
    if (auto v = argValue(argc, argv, "gameMode")) options.gameMode = *v;
    if (auto v = argValue(argc, argv, "viewDistance")) options.viewDistance = std::atoi(v->c_str());
    if (options.viewDistance <= 0) options.viewDistance = 8;

    std::filesystem::path gameDir = ".";
    if (auto v = argValue(argc, argv, "gameDir")) gameDir = *v;
    const auto jsDir = util::ensureJavastoneData(gameDir);
    std::filesystem::path assetRoot;
    if (auto v = argValue(argc, argv, "assetsDir")) assetRoot = *v;
    else if (std::filesystem::exists(jsDir / "assets")) assetRoot = jsDir / "assets";
    else assetRoot = gameDir / "assets";
    util::installCrashHandlers(jsDir / "logs");

    server::DedicatedServer server;
    g_dedicatedServer = &server;
    std::signal(SIGINT, handleInterrupt);
    std::signal(SIGTERM, handleInterrupt);

    if (!server.start(options, assetRoot.string())) {
        ::util::Logger::error("Server", "JavaStone server: failed to start on port " + std::to_string(options.port));
        g_dedicatedServer = nullptr;
        return 2;
    }

    server.run();
    g_dedicatedServer = nullptr;
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        // JS_DEBUG=1 lowers the log floor to DEBUG so chunk/network traces
        // (JS_CHUNK_DEBUG) and other debug() calls actually print.
        if (std::getenv("JS_DEBUG")) {
            ::util::Logger::setMinLevel(::util::Logger::Level::Debug);
        }
        if (hasFlag(argc, argv, "version")) {
            const auto version = Version::MinecraftVersion::create();
            std::cout << "JavaStone Minecraft source version " << version.getName()
                      << "; network protocol: Minecraft 1.16.1 ("
                      << network::packet::c2s::handshake::JAVA_REFERENCE_PROTOCOL_VERSION
                      << ")\n";
            return 0;
        }
        util::installCrashHandlers("javastone/logs");
        // Initialize command system first so suggestions can read the registry
        server::command::CommandManager::init();
        server::command::CommandSuggestionRegistry::getInstance().initializeDefaults();
        world::structure::StructureRegistry::REGISTRY.initialize();

        if (hasFlag(argc, argv, "server")) {
            return runDedicatedServer(argc, argv);
        }
        if (hasFlag(argc, argv, "movement-test")) {
            return client::runMovementTest();
        }
        if (hasFlag(argc, argv, "monument-test")) {
            // Dev test: find ocean monument starts for a seed, run the
            // shouldStartAt biome gate, then generate the covered chunks
            // and count monument blocks.
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            const int R = argValue(argc, argv, "radius")
                ? std::atoi(argValue(argc, argv, "radius")->c_str()) : 160;
            int found = 0, gated = 0;
            for (int cx = -R; cx <= R; ++cx) {
                for (int cz = -R; cz <= R; ++cz) {
                    const auto [sx, sz] = world::structure::StructureFeature::
                        getSpacedStartChunk(seed, cx, cz, 32, 5, 10387313);
                    if (sx != cx || sz != cz) continue;
                    ++found;
                    const int wx = sx * 16 + 9, wz = sz * 16 + 9;
                    // biome gate over chunks covering the two areas
                    auto areaOk = [&](int radius, auto pred) {
                        const int x0 = (wx - radius) / 16, x1 = (wx + radius) / 16;
                        const int z0 = (wz - radius) / 16, z1 = (wz + radius) / 16;
                        for (int chx = x0; chx <= x1; ++chx)
                            for (int chz = z0; chz <= z1; ++chz) {
                                auto bm = world::ChunkSerializer::generateBiomeMap(
                                    seed, chx * 16, chz * 16, 16, 16);
                                for (std::uint8_t id : bm) {
                                    const auto& b = world::gen::BiomeRegistry::fromRawId(id);
                                    if (!pred(b)) return false;
                                }
                            }
                        return true;
                    };
                    auto hasMon = [](const world::gen::BiomeDefinition& b) {
                        return b.name.find("ocean") != std::string::npos;
                    };
                    auto ocOrRiver = [](const world::gen::BiomeDefinition& b) {
                        return b.name.find("ocean") != std::string::npos || b.name == "river";
                    };
                    if (!areaOk(16, hasMon) || !areaOk(29, ocOrRiver)) continue;
                    ++gated;
                    // generate the 4x4 chunks the monument can touch and count
                    long prismarine = 0, lantern = 0, gold = 0;
                    for (int chx = sx - 2; chx <= sx + 1; ++chx)
                        for (int chz = sz - 2; chz <= sz + 1; ++chz) {
                            auto blocks = world::ChunkSerializer::generateBlockVolume(
                                seed, chx * 16, chz * 16, 16, 16, 0, 256);
                            const auto pb = static_cast<std::uint16_t>(block::Blocks::stateId("prismarine", {}));
                            const auto pbr = static_cast<std::uint16_t>(block::Blocks::stateId("prismarine_bricks", {}));
                            const auto dp = static_cast<std::uint16_t>(block::Blocks::stateId("dark_prismarine", {}));
                            const auto sl = static_cast<std::uint16_t>(block::Blocks::stateId("sea_lantern", {}));
                            const auto gb = static_cast<std::uint16_t>(block::Blocks::stateId("gold_block", {}));
                            for (std::uint16_t b : blocks) {
                                prismarine += (b == pb || b == pbr || b == dp);
                                lantern += (b == sl);
                                gold += (b == gb);
                            }
                        }
                    std::fprintf(stderr,
                        "[monument] start (%d,%d) prismarine=%ld lantern=%ld gold=%ld\n",
                        sx, sz, prismarine, lantern, gold);
                }
            }
            std::fprintf(stderr, "[monument] %d spaced starts, %d passed gate (seed %lld)\n",
                         found, gated, (long long)seed);
            return 0;
        }
        if (hasFlag(argc, argv, "portal-test")) {
            // Dev test: find ruined portal starts, generate the chunks
            // they cover, and verify chest blocks got loot tables.
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            const int R = argValue(argc, argv, "radius")
                ? std::atoi(argValue(argc, argv, "radius")->c_str()) : 200;
            int portals = 0;
            for (int cx = -R; cx <= R; ++cx) {
                for (int cz = -R; cz <= R; ++cz) {
                    const auto [sx, sz] = world::structure::StructureFeature::
                        getSpacedStartChunk(seed, cx, cz, 40, 15, 34222645);
                    if (sx != cx || sz != cz) continue;
                    ++portals;
                    int chests = 0, withLoot = 0;
                    for (int chx = sx - 3; chx <= sx + 2; ++chx)
                        for (int chz = sz - 3; chz <= sz + 2; ++chz) {
                            auto blocks = world::ChunkSerializer::generateBlockVolume(
                                seed, chx * 16, chz * 16, 16, 16, 0, 256);
                            for (int i = 0; i < 16 * 16 * 256; ++i) {
                                const std::uint16_t b = blocks[i];
                                const auto& def = block::Blocks::fromRawId(b);
                                if (def.name != "minecraft:chest") continue;
                                const int lx = i % 16, lz = (i / 16) % 16,
                                          ly = i / (16 * 16);
                                ++chests;
                                if (!world::ChestLoot::lookup(
                                        0, chx * 16 + lx, ly, chz * 16 + lz)
                                     .empty())
                                    ++withLoot;
                            }
                        }
                    std::fprintf(stderr,
                        "[portal] start (%d,%d) chests=%d withLoot=%d\n",
                        sx, sz, chests, withLoot);
                }
            }
            std::fprintf(stderr, "[portal] %d spaced starts (seed %lld)\n",
                         portals, (long long)seed);
            return 0;
        }
        if (hasFlag(argc, argv, "end-test")) {
            // Dev test: find a valid end-city start chunk, generate the
            // end chunks around it, and count city blocks (purpur family
            // + end stone bricks) to smoke-test the piece graph.
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            const int R = argValue(argc, argv, "radius")
                ? std::atoi(argValue(argc, argv, "radius")->c_str()) : 60;
            int cities = 0;
            for (int cx = -R; cx <= R && cities == 0; ++cx) {
                for (int cz = -R; cz <= R && cities == 0; ++cz) {
                    const auto [sx, sz] = world::structure::StructureFeature::
                        getSpacedStartChunk(seed, cx, cz, 20, 11, 10387313,
                                            true);
                    if (sx != cx || sz != cz) continue;
                    if (!world::ChunkSerializer::endCityStartChunkValid(
                            seed, sx, sz))
                        continue;
                    ++cities;
                    long purpur = 0, bricks = 0, total = 0;
                    for (int chx = sx - 4; chx <= sx + 4; ++chx)
                        for (int chz = sz - 4; chz <= sz + 4; ++chz) {
                            auto blocks = world::ChunkSerializer::
                                generateEndBlockVolume(seed, chx * 16,
                                                       chz * 16, 16, 16,
                                                       0, 256);
                            for (std::uint16_t b : blocks) {
                                const auto& def = block::Blocks::fromRawId(b);
                                ++total;
                                if (def.name.find("purpur") !=
                                    std::string::npos) ++purpur;
                                if (def.name == "minecraft:end_stone_bricks")
                                    ++bricks;
                            }
                        }
                    std::fprintf(stderr,
                        "[endcity] start (%d,%d) purpur=%ld bricks=%ld blocks=%ld\n",
                        sx, sz, purpur, bricks, total);
                }
            }
            std::fprintf(stderr, "[endcity] %d valid starts (seed %lld)\n",
                         cities, (long long)seed);
            return 0;
        }
        if (hasFlag(argc, argv, "locate-test")) {
            // Dev test: exercise StructureManager::locateStructure for
            // every registered structure name (same path /locate uses).
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            const int radius = argValue(argc, argv, "radius")
                ? std::atoi(argValue(argc, argv, "radius")->c_str()) : 512;
            auto biomeAt = [&](int wx, int wz)
                -> const world::gen::BiomeDefinition& {
                auto map = world::ChunkSerializer::generateBiomeMap(
                    seed, wx, wz, 1, 1);
                return world::gen::BiomeRegistry::fromRawId(map.empty() ? 1 : map[0]);
            };
            for (const auto& name :
                 world::structure::StructureRegistry::REGISTRY.getAllStructureNames()) {
                const auto hit = world::structure::StructureManager::locateStructure(
                    name, seed, 0, 0, radius, biomeAt);
                std::fprintf(stderr, "[locate] %-24s -> %s\n", name.c_str(),
                    hit ? (std::to_string(hit->x) + "," + std::to_string(hit->z)).c_str()
                        : "not found");
            }
            return 0;
        }
        if (hasFlag(argc, argv, "leveldat-test")) {
            // Dev test: exercise the level.dat round-trip — write a world
            // via saveWorld(seed, ...) with pending generator metadata and a
            // SavedWorldRuntimeState, then readProperties()/loadWorldMetadata
            // back and verify every persisted field survives.
            const std::filesystem::path dir =
                std::filesystem::temp_directory_path() / "javastone_leveldat_test";
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
            int failures = 0;
            auto check = [&](bool ok, const char* what) {
                std::fprintf(stderr, "[leveldat] %-40s %s\n", what, ok ? "OK" : "FAIL");
                if (!ok) ++failures;
            };
            {
                world::WorldSaveHandler handler(dir.string(), nullptr, nullptr);
                world::SavedWorldMetadata meta;
                meta.levelName = "RoundTrip";
                meta.hardcore = true;
                meta.allowCommands = false;
                meta.difficulty = 1;
                meta.structures = false;
                meta.bonusChest = true;
                meta.generatorType = world::WorldGeneratorType::Flat;
                meta.flatOptions.layers = {
                    {1, "minecraft:bedrock"},
                    {2, "minecraft:dirt"},
                    {3, "minecraft:grass_block"},
                };
                meta.flatOptions.biome = "minecraft:plains";
                meta.worldAge = 123456;
                meta.dayTime = 67890;
                meta.rainTime = 500;
                meta.raining = true;
                meta.thunderTime = 300;
                meta.thundering = true;
                meta.clearWeatherTime = 100;
                meta.difficultyLocked = true;
                meta.gameRules["doDaylightCycle"] = "false";
                meta.gameRules["keepInventory"] = "true";
                meta.serverBrands = {"vanilla", "fml"};
                handler.setPendingWorldGen(meta);
                world::SavedWorldRuntimeState runtime;
                runtime.worldAge = 999;
                runtime.dayTime = 11111;
                runtime.rainTime = 42;
                runtime.raining = true;
                runtime.difficultyLocked = true;
                runtime.gameRules["doMobSpawning"] = "false";
                runtime.gameRules["doDaylightCycle"] = "true";
                check(handler.saveWorld(424242, "survival", "RoundTrip",
                                        10, 64, -20, {}, nullptr,
                                        meta.difficulty, &runtime),
                      "saveWorld(runtime)");
            }
            {
                world::WorldSaveHandler reader(dir.string(), nullptr, nullptr);
                std::unique_ptr<world::level::LevelProperties> props(reader.readProperties());
                check(props != nullptr, "readProperties() returns props");
                if (props) {
                    check(props->seed == 424242, "seed round-trips");
                    check(props->getLevelName() == "RoundTrip", "level name round-trips");
                    check(props->isHardcore(), "hardcore flag");
                    check(!props->areCommandsAllowed(), "allowCommands flag");
                    check(props->getDifficulty() == 1, "difficulty");
                    check(!props->hasStructures(), "MapFeatures=false");
                    check(props->bonusChest, "bonusChest");
                    check(props->generatorType == world::WorldGeneratorType::Flat,
                          "generatorType=flat");
                    check(props->flatOptions.layers.size() == 3 &&
                          props->flatOptions.layers[2].block == "minecraft:grass_block",
                          "flat layers round-trip");
                    check(props->flatOptions.biome == "minecraft:plains", "flat biome");
                    check(props->getTime() == 999, "Time (worldAge) runtime value");
                    check(props->getTimeOfDay() == 11111, "DayTime runtime value");
                    check(props->raining && props->rainTime == 42, "rain state");
                    check(props->difficultyLocked, "DifficultyLocked");
                    check(props->levelInfo().gameRules.at("doDaylightCycle") == "true" &&
                          props->levelInfo().gameRules.at("doMobSpawning") == "false",
                          "GameRules runtime values");
                    check(props->serverBrands.size() == 2, "ServerBrands");
                }
                world::SavedWorldMetadata meta;
                check(reader.loadWorldMetadata(meta), "loadWorldMetadata");
                if (!meta.gameRules.empty()) {
                    check(meta.gameRules.count("doMobSpawning") == 1,
                          "metadata gamerules readable");
                }
            }
            // Second round-trip: LevelProperties -> saveWorld(props) -> read.
            {
                world::WorldSaveHandler handler(dir.string(), nullptr, nullptr);
                auto props = std::make_unique<world::level::LevelProperties>();
                props->seed = 777;
                props->generatorType = world::WorldGeneratorType::Default;
                props->setLevelName("PropsSave");
                props->setGameMode(1);
                props->setDifficulty(3);
                props->setSpawnPos(5, 70, -5);
                props->setTime(4321);
                props->setTimeOfDay(86400);
                props->setRaining(false);
                props->setThundering(true);
                props->setThunderTime(7777);
                props->worldBorder.centerX = 100.5;
                props->worldBorder.size = 1000.0;
                handler.saveWorld(props.get());
            }
            {
                world::WorldSaveHandler reader(dir.string(), nullptr, nullptr);
                std::unique_ptr<world::level::LevelProperties> props(reader.readProperties());
                check(props && props->seed == 777, "props seed");
                check(props && props->getLevelName() == "PropsSave", "props name");
                check(props && props->getGameMode() == 1, "props gameMode=creative");
                check(props && props->getDifficulty() == 3, "props difficulty=hard");
                check(props && props->getTime() == 4321 &&
                      props->getTimeOfDay() == 86400, "props time/daytime");
                check(props && props->thundering && props->thunderTime == 7777 &&
                      !props->raining, "props weather");
                check(props && props->worldBorder.centerX == 100.5 &&
                      props->worldBorder.size == 1000.0, "world border");
            }
            std::filesystem::remove_all(dir, ec);
            std::fprintf(stderr, "[leveldat] %s (%d failures)\n",
                         failures ? "FAILURES" : "ALL PASS", failures);
            return failures ? 1 : 0;
        }
        if (hasFlag(argc, argv, "preset-test")) {
            // Dev test: generate chunks under each NoiseConfig preset
            // (single-biome surface/caves/floating_islands) and the
            // debug world type; report block histograms + top solid Y.
            // Debug needs the full block registry for the state grid.
            std::filesystem::path bsDir;
            if (auto v = argValue(argc, argv, "assetsDir"))
                bsDir = std::filesystem::path(*v) / "minecraft" / "blockstates";
            else if (std::filesystem::is_directory("javastone/assets/minecraft/blockstates"))
                bsDir = "javastone/assets/minecraft/blockstates";
            else
                bsDir = "assets/minecraft/blockstates";
            block::Blocks::initialize(bsDir);
            std::fprintf(stderr, "[preset] block states=%zu\n",
                         block::Blocks::allStateIds().size());
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            struct Case { world::WorldGeneratorType type; const char* name;
                          const char* chunkGen; };
            const Case cases[] = {
                {world::WorldGeneratorType::SingleBiomeSurface, "surface", "overworld"},
                {world::WorldGeneratorType::SingleBiomeCaves, "caves", "caves"},
                {world::WorldGeneratorType::SingleBiomeFloatingIslands,
                 "floating_islands", "floating_islands"},
                {world::WorldGeneratorType::DebugAllBlockStates, "debug", ""},
            };
            for (const Case& c : cases) {
                world::WorldGenSettings gs;
                gs.type = c.type;
                gs.buffet.biomeSourceType = "fixed";
                gs.buffet.biomes = {"minecraft:plains"};
                gs.buffet.generatorType = c.chunkGen;
                world::setActiveWorldGenSettings(gs);
                long stone = 0, water = 0, air = 0, bedrock = 0, other = 0;
                int topY = -1;
                for (int cx = -2; cx <= 2; ++cx)
                    for (int cz = -2; cz <= 2; ++cz) {
                        auto blocks = world::ChunkSerializer::generateBlockVolume(
                            seed, cx * 16, cz * 16, 16, 16, 0, 256);
                        for (int by = 255; by >= 0; --by) {
                            for (int bz = 0; bz < 16; ++bz)
                                for (int bx = 0; bx < 16; ++bx) {
                                    const std::uint16_t id =
                                        blocks[(static_cast<std::size_t>(by) * 16 + bz) * 16 + bx];
                                    if (id == 0) ++air;
                                    else {
                                        const auto& def = block::Blocks::fromRawId(id);
                                        if (def.name == "minecraft:stone") ++stone;
                                        else if (def.name == "minecraft:water") ++water;
                                        else if (def.name == "minecraft:bedrock") ++bedrock;
                                        else ++other;
                                        if (by > topY) topY = by;
                                    }
                                }
                        }
                    }
                std::fprintf(stderr,
                    "[preset] %-18s stone=%ld water=%ld bedrock=%ld other=%ld air=%ld topY=%d\n",
                    c.name, stone, water, bedrock, other, air, topY);
            }
            world::setActiveWorldGenSettings(world::WorldGenSettings{});
            return 0;
        }
        if (hasFlag(argc, argv, "bench-chunks")) {
            // Dev benchmark: times the per-chunk terrain pipeline
            // (noise columns, trilinear fill, carving, features, decor)
            // exactly as ServerWorld::makeChunkData invokes it.
            const int count = argValue(argc, argv, "count")
                ? std::atoi(argValue(argc, argv, "count")->c_str()) : 8;
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            double totalMs = 0.0;
            for (int i = 0; i < count; ++i) {
                const auto t0 = std::chrono::steady_clock::now();
                auto blocks = ::world::ChunkSerializer::generateBlockVolume(
                    seed, i * 16, 0, 16, 16, 0, 256);
                auto biomes = ::world::ChunkSerializer::generateBiomeMap(
                    seed, i * 16, 0, 16, 16);
                const auto t1 = std::chrono::steady_clock::now();
                const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                totalMs += ms;
                std::fprintf(stderr, "[bench] chunk %d (%d,0): %.1f ms (%zu blocks)\n",
                             i, i * 16, ms, blocks.size());
                (void)biomes;
            }
            std::fprintf(stderr, "[bench] avg %.1f ms/chunk over %d\n",
                         totalMs / std::max(1, count), count);
            return 0;
        }

        const Client::MainArguments arguments = Client::MainArguments::parse(argc, argv);
        const auto jsDir = util::ensureJavastoneData(arguments.gameDirectory);
        // Point crash reports at the same logs dir the client logger uses.
        util::installCrashHandlers(jsDir / "logs");
        for (const auto& ignored : arguments.ignoredArguments) {
            ::util::Logger::warn("Client", "Ignoring unrecognized argument: " + ignored);
        }
        Client::MinecraftClient client(arguments);
        client.run();
    } catch (const std::exception& error) {
        ::util::Logger::error("Client", std::string("JavaStone: ") + error.what()
                  + "\nUsage: JavaStone [client options]\n"
                  + "       JavaStone --server [--port N] [--seed S] [--worldName NAME]");
        return 2;
    }

    return 0;
}
