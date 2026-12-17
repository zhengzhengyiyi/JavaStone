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
#include "server/command/LocateCommand.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/SpeedrunSeedSearch.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/StructureManager.h"
#include "world/structure/StructureRegistry.h"
#include "world/WorldSaveHandler.h"
#include "world/level/LevelProperties.h"
#include "world/level/storage/LevelStorageException.h"
#include "world/gen/BiomeLayers.h"
#include "world/gen/BiomeRegistry.h"
#include "world/gen/feature/VanillaFeatures.h"
#include "block/Blocks.h"

#include <csignal>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <random>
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
                                     .table.empty())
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
                long stone = 0, water = 0, air = 0, bedrock = 0, other = 0,
                     lava = 0;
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
                                        else if (def.name == "minecraft:lava") ++lava;
                                        else ++other;
                                        if (by > topY) topY = by;
                                    }
                                }
                        }
                    }
                std::fprintf(stderr,
                    "[preset] %-18s stone=%ld water=%ld lava=%ld bedrock=%ld other=%ld air=%ld topY=%d\n",
                    c.name, stone, water, lava, bedrock, other, air, topY);
            }
            world::setActiveWorldGenSettings(world::WorldGenSettings{});
            return 0;
        }
        if (hasFlag(argc, argv, "locatefeature-test")) {
            // Dev test: run the real /locatefeature command path against
            // a seed — synthetic CommandSource at (x,z)=(0,0) or --x/--z.
            std::filesystem::path bsDir;
            if (auto v = argValue(argc, argv, "assetsDir"))
                bsDir = std::filesystem::path(*v) / "minecraft" / "blockstates";
            else if (std::filesystem::is_directory("javastone/assets/minecraft/blockstates"))
                bsDir = "javastone/assets/minecraft/blockstates";
            else
                bsDir = "assets/minecraft/blockstates";
            block::Blocks::initialize(bsDir);
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 11;
            const int px = argValue(argc, argv, "x")
                ? std::atoi(argValue(argc, argv, "x")->c_str()) : 0;
            const int pz = argValue(argc, argv, "z")
                ? std::atoi(argValue(argc, argv, "z")->c_str()) : 0;
            auto samplers = world::gen::layeredBiomes(seed);
            server::command::CommandSource source;
            source.worldSeed = seed;
            source.x = px;
            source.z = pz;
            source.biomeAt = [samplers](int wx, int wz)
                -> const world::gen::BiomeDefinition& {
                return world::gen::BiomeRegistry::fromRawId(
                    static_cast<std::uint8_t>(samplers->cell(wx, wz)));
            };
            const auto t0 = std::chrono::steady_clock::now();
            const auto result = server::command::LocateCommand::executeFeature(
                source, {"lava_lake"});
            const double sec = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - t0).count();
            std::fprintf(stderr, "[locatefeature] seed=%lld ok=%d (%.1fs) %s\n",
                static_cast<long long>(seed), result.success ? 1 : 0, sec,
                result.message.c_str());
            return result.success ? 0 : 1;
        }
        if (hasFlag(argc, argv, "chunktest")) {
            // Dev test: run the real padded live-chunk path for one chunk
            // and report lava/water cell counts — verifies border-spanning
            // features (lava lakes) survive the 16x16 crop.
            std::filesystem::path bsDir;
            if (auto v = argValue(argc, argv, "assetsDir"))
                bsDir = std::filesystem::path(*v) / "minecraft" / "blockstates";
            else if (std::filesystem::is_directory("javastone/assets/minecraft/blockstates"))
                bsDir = "javastone/assets/minecraft/blockstates";
            else
                bsDir = "assets/minecraft/blockstates";
            block::Blocks::initialize(bsDir);
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 11;
            const int cx = argValue(argc, argv, "cx")
                ? std::atoi(argValue(argc, argv, "cx")->c_str()) : 0;
            const int cz = argValue(argc, argv, "cz")
                ? std::atoi(argValue(argc, argv, "cz")->c_str()) : 1;
            const auto t0 = std::chrono::steady_clock::now();
            const auto blocks =
                world::ChunkSerializer::generateOverworldChunkBlocks(seed, cx, cz);
            const double ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
            int lava = 0, water = 0, air = 0, solid = 0;
            int minLX = 999, maxLX = -1, minLZ = 999, maxLZ = -1,
                minLY = 999, maxLY = -1;
            long long sx = 0, sz = 0; int sc = 0;
            for (int y = 0; y < 256; ++y)
                for (int z = 0; z < 16; ++z)
                    for (int x = 0; x < 16; ++x) {
                        const std::uint16_t id =
                            blocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                        if (id == 0) { ++air; continue; }
                        const auto& n = block::Blocks::fromRawId(id).name;
                        if (n == "minecraft:lava") {
                            ++lava;
                            minLX = std::min(minLX, x); maxLX = std::max(maxLX, x);
                            minLZ = std::min(minLZ, z); maxLZ = std::max(maxLZ, z);
                            minLY = std::min(minLY, y); maxLY = std::max(maxLY, y);
                            sx += cx * 16 + x; sz += cz * 16 + z; ++sc;
                            if (lava <= 40)
                                std::fprintf(stderr, "  lava at (%d,%d,%d)\n",
                                    cx * 16 + x, y, cz * 16 + z);
                        }
                        else if (n == "minecraft:water") ++water;
                        else if (block::Blocks::fromRawId(id).solid) ++solid;
                    }
            std::fprintf(stderr,
                "[chunktest] seed=%lld chunk=(%d,%d) lava=%d water=%d solid=%d air=%d (%.0fms)\n",
                static_cast<long long>(seed), cx, cz, lava, water, solid,
                air, ms);
            if (sc)
                std::fprintf(stderr,
                    "  lava bbox local x[%d..%d] y[%d..%d] z[%d..%d] world-centroid=(%lld,%lld)\n",
                    minLX, maxLX, minLY, maxLY, minLZ, maxLZ,
                    sx / sc, sz / sc);
            return 0;
        }
        if (hasFlag(argc, argv, "lava-test")) {
            // Dev test: generate the spawn volume for a seed and report
            // every lava cell — world position, depth below the local
            // surface, and distance from spawn. Distinguishes surface
            // lava pools from deep cave/aquifer lava.
            std::filesystem::path bsDir;
            if (auto v = argValue(argc, argv, "assetsDir"))
                bsDir = std::filesystem::path(*v) / "minecraft" / "blockstates";
            else if (std::filesystem::is_directory("javastone/assets/minecraft/blockstates"))
                bsDir = "javastone/assets/minecraft/blockstates";
            else
                bsDir = "assets/minecraft/blockstates";
            block::Blocks::initialize(bsDir);
            const std::int64_t seed = argValue(argc, argv, "seed")
                ? parseSeed(*argValue(argc, argv, "seed")) : 42;
            const int radius = argValue(argc, argv, "radius")
                ? std::atoi(argValue(argc, argv, "radius")->c_str()) : 80;
            const int size = radius * 2;
            const auto blocks = world::ChunkSerializer::generateBlockVolume(
                seed, -radius, -radius, size, size, 0, 256);
            const int W = size, D = size, H = 256;
            // Column top-solid Y for surface-depth reporting.
            std::vector<int> topY(static_cast<std::size_t>(W) * D, -1);
            for (int lz = 0; lz < D; ++lz)
                for (int lx = 0; lx < W; ++lx) {
                    for (int y = H - 1; y >= 0; --y) {
                        const std::uint16_t id =
                            blocks[(static_cast<std::size_t>(y) * D + lz) * W + lx];
                        if (id != 0) { topY[static_cast<std::size_t>(lz) * W + lx] = y; break; }
                    }
                }
            int total = 0, surface = 0, nearCnt = 0, exposedCnt = 0, openNearCnt = 0;
            struct LavaCell { int x, y, z; };
            std::vector<LavaCell> lavaCells;
            for (int y = 0; y < H; ++y)
                for (int lz = 0; lz < D; ++lz)
                    for (int lx = 0; lx < W; ++lx) {
                        const std::uint16_t id =
                            blocks[(static_cast<std::size_t>(y) * D + lz) * W + lx];
                        if (id == 0) continue;
                        if (block::Blocks::fromRawId(id).name != "minecraft:lava")
                            continue;
                        ++total;
                        const int wx = lx - radius, wz = lz - radius;
                        lavaCells.push_back({wx, y, wz});
                        const double dist = std::hypot(wx + 0.0, wz + 0.0);
                        const int ty = topY[static_cast<std::size_t>(lz) * W + lx];
                        const int depth = ty - y; // blocks below surface
                        // "Exposed": no solid block anywhere in the
                        // column above — same test the seed search uses.
                        bool exposed = true;
                        for (int ay = y + 1; ay < H; ++ay) {
                            const std::uint16_t aid =
                                blocks[(static_cast<std::size_t>(ay) * D + lz) * W + lx];
                            if (aid != 0 && block::Blocks::fromRawId(aid).solid) {
                                exposed = false;
                                break;
                            }
                        }
                        if (depth <= 6) ++surface;
                        if (exposed) ++exposedCnt;
                        if (dist <= 64.0) ++nearCnt;
                        if (exposed && dist <= 64.0) ++openNearCnt;
                        if (total <= 200 || depth <= 6 || (exposed && dist <= 64.0)) {
                            std::fprintf(stderr,
                                "[lava] (%d,%d,%d) dist=%.0f depth=%d%s%s\n",
                                wx, y, wz, dist, depth,
                                depth <= 6 ? " SURFACE" : "",
                                exposed ? " EXPOSED" : "");
                            if (exposed && dist <= 64.0) {
                                // Dump the column above so we can see
                                // whether the lava is open to the sky.
                                std::fprintf(stderr, "       above:");
                                for (int ay = y + 1; ay <= std::min(y + 8, H - 1); ++ay) {
                                    const std::uint16_t aid =
                                        blocks[(static_cast<std::size_t>(ay) * D + lz) * W + lx];
                                    const char* an = aid == 0 ? "air" :
                                        block::Blocks::fromRawId(aid).name.c_str();
                                    std::fprintf(stderr, " %s", an);
                                }
                                std::fprintf(stderr, "\n");
                                // 5x5 slice at lava level + one above:
                                // L=lava .=air #=solid ?=other-fluid.
                                for (int ay = y; ay <= y + 1 && ay < H; ++ay) {
                                    std::fprintf(stderr, "       y=%d ", ay);
                                    for (int dz = -2; dz <= 2; ++dz)
                                        for (int dx = -2; dx <= 2; ++dx) {
                                            const int sx = lx + dx, sz = lz + dz;
                                            if (sx < 0 || sz < 0 || sx >= W || sz >= D) {
                                                std::fprintf(stderr, "?"); continue;
                                            }
                                            const std::uint16_t sid =
                                                blocks[(static_cast<std::size_t>(ay) * D + sz) * W + sx];
                                            if (sid == 0) std::fprintf(stderr, ".");
                                            else {
                                                const auto& dn = block::Blocks::fromRawId(sid).name;
                                                if (dn == "minecraft:lava") std::fprintf(stderr, "L");
                                                else if (dn == "minecraft:water") std::fprintf(stderr, "w");
                                                else std::fprintf(stderr, "#");
                                            }
                                        }
                                    std::fprintf(stderr, "\n");
                                }
                            }
                        }
                    }
            std::fprintf(stderr,
                "[lava] seed=%lld radius=%d total=%d surfacePools=%d exposed=%d within64=%d exposedNear=%d\n",
                static_cast<long long>(seed), radius, total, surface, exposedCnt,
                nearCnt, openNearCnt);

            // Cross-check: every lava_lake decorator position the
            // replicated roll predicts vs. real lava in the volume.
            // LakeFeature walks down from the anchor to the surface,
            // steps down 4, then lays lava ~4 below that — so real lava
            // should sit within ~20 blocks horizontally of the anchor
            // at roughly terrainSurfaceY-4..-1.
            auto samplers = world::gen::layeredBiomes(seed);
            int predicted = 0, matched = 0, outOfVolume = 0;
            const int chunkSpan = (radius + 15) / 16 + 1;
            for (int cx = -chunkSpan; cx <= chunkSpan; ++cx) {
                for (int cz = -chunkSpan; cz <= chunkSpan; ++cz) {
                    const auto& biome = world::gen::BiomeRegistry::fromRawId(
                        static_cast<std::uint8_t>(
                            samplers->cell(cx * 16 + 8, cz * 16 + 8)));
                    const auto positions =
                        world::gen::feature::decoratedFeaturePositions(
                            seed, cx, cz, biome.name, "lava_lake");
                    for (const auto& pos : positions) {
                        ++predicted;
                        const int surf = world::ChunkSerializer::terrainSurfaceY(
                            seed, pos.getX(), pos.getZ());
                        bool inVol = std::abs(pos.getX()) <= radius &&
                                     std::abs(pos.getZ()) <= radius;
                        if (!inVol) { ++outOfVolume; continue; }
                        // Same criteria as LocateCommand::verifyLake:
                        // lava/water fluid inside the blob window near the
                        // surface with a clear column above (no solid; for
                        // lava also no water).
                        bool found = false;
                        LavaCell best{-9999, -9999, -9999};
                        int bestDy = 1 << 30, visCount = 0;
                        const int x0 = std::max(0, pos.getX() - 2 - (-radius));
                        const int x1 = std::min(W - 1, pos.getX() + 18 - (-radius));
                        const int z0 = std::max(0, pos.getZ() - 2 - (-radius));
                        const int z1 = std::min(D - 1, pos.getZ() + 18 - (-radius));
                        const int y0 = std::max(0, surf - 20);
                        const int y1 = std::min(H - 1, surf + 5);
                        for (int yy = y0; yy <= y1; ++yy)
                            for (int zz = z0; zz <= z1; ++zz)
                                for (int xx = x0; xx <= x1; ++xx) {
                                    const std::uint16_t id = blocks[
                                        (static_cast<std::size_t>(yy) * D + zz) * W + xx];
                                    if (id == 0) continue;
                                    const auto& dn = block::Blocks::fromRawId(id).name;
                                    if (dn != "minecraft:lava") continue;
                                    const int cwx = xx - radius, cwz = zz - radius;
                                    found = true;
                                    // Visibility: column above must have
                                    // no solid; lava also rejects water.
                                    bool visible = true;
                                    for (int ay = yy + 1;
                                         ay <= std::min(H - 1, surf + 5);
                                         ++ay) {
                                        const std::uint16_t aid = blocks[
                                            (static_cast<std::size_t>(ay) * D + zz) * W + xx];
                                        if (aid == 0) continue;
                                        const auto& an =
                                            block::Blocks::fromRawId(aid).name;
                                        const bool aSolid =
                                            block::Blocks::fromRawId(aid).solid;
                                        if (an == "minecraft:lava" ||
                                            an == "minecraft:water" ||
                                            aSolid) {
                                            if (aSolid ||
                                                (dn == "minecraft:lava" &&
                                                 an == "minecraft:water")) {
                                                visible = false;
                                                break;
                                            }
                                            continue;
                                        }
                                    }
                                    if (visible) {
                                        ++visCount;
                                        const int dy = std::abs(yy - (surf - 4));
                                        if (dy < bestDy) {
                                            bestDy = dy;
                                            best = {cwx, yy, cwz};
                                        }
                                    }
                                }
                        if (found) ++matched;
                        std::fprintf(stderr,
                            "[predict] (%d,%d,%d) surf=%d lava=%s vis=%d near=(%d,%d,%d)\n",
                            pos.getX(), pos.getY(), pos.getZ(), surf,
                            found ? "YES" : "NO", visCount,
                            best.x, best.y, best.z);
                    }
                }
            }
            std::fprintf(stderr,
                "[predict] total=%d matched=%d outOfVolume=%d\n",
                predicted, matched, outOfVolume);
            return 0;
        }
        if (hasFlag(argc, argv, "speedrun-test")) {
            // Dev test for the Dimension Seeds "Auto Speedrun Seed"
            // search: runs the real finder and reports the seed pair.
            std::filesystem::path bsDir;
            if (auto v = argValue(argc, argv, "assetsDir"))
                bsDir = std::filesystem::path(*v) / "minecraft" / "blockstates";
            else if (std::filesystem::is_directory("javastone/assets/minecraft/blockstates"))
                bsDir = "javastone/assets/minecraft/blockstates";
            else
                bsDir = "assets/minecraft/blockstates";
            block::Blocks::initialize(bsDir);
            world::SpeedrunSeedResult result;
            const auto t0 = std::chrono::steady_clock::now();
            // --seconds=N aborts the search after N seconds (debug aid).
            const double limit = argValue(argc, argv, "seconds")
                ? std::atof(argValue(argc, argv, "seconds")->c_str()) : 0.0;
            const bool ok = world::SpeedrunSeedSearch::find(
                result,
                [](std::int64_t tried) {
                    if (tried % 256 == 0)
                        std::fprintf(stderr, "[speedrun] %lld candidates\n",
                                     static_cast<long long>(tried));
                },
                [&t0, limit] {
                    return limit > 0.0 &&
                        std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - t0)
                                .count() > limit;
                });
            const auto t1 = std::chrono::steady_clock::now();
            const double sec = std::chrono::duration<double>(t1 - t0).count();
            if (ok) {
                // Independent re-check of the reported pair.
                const bool owOk = world::SpeedrunSeedSearch::overworldSeedMatches(result.overworldSeed);
                const bool ntOk = world::SpeedrunSeedSearch::netherSeedMatches(result.netherSeed);
                std::fprintf(stderr,
                    "[speedrun] FOUND overworld=%lld nether=%lld (%.1fs) recheck ow=%d nether=%d\n",
                    static_cast<long long>(result.overworldSeed),
                    static_cast<long long>(result.netherSeed), sec,
                    owOk ? 1 : 0, ntOk ? 1 : 0);
            } else {
                std::fprintf(stderr, "[speedrun] not found (%.1fs)\n", sec);
            }
            return ok ? 0 : 1;
        }
        if (hasFlag(argc, argv, "seedstats")) {
            // Dev test: sample random seeds and report per-criterion
            // pass rates so we can see which stage bottlenecks the
            // speedrun search. --n= cheap overworld samples,
            // --m= expensive (volume-scan) samples, --nether= nether.
            const int nCheap = argValue(argc, argv, "n")
                ? std::atoi(argValue(argc, argv, "n")->c_str()) : 2000;
            const int nExp = argValue(argc, argv, "m")
                ? std::atoi(argValue(argc, argv, "m")->c_str()) : 100;
            const int nNether = argValue(argc, argv, "nether")
                ? std::atoi(argValue(argc, argv, "nether")->c_str()) : 2000;
            std::random_device rd;
            std::mt19937_64 rng((static_cast<std::uint64_t>(rd()) << 32) ^ rd());
            int cVillage = 0, cTemple = 0, cPortal = 0, cStrong = 0;
            int eLava = 0, eChest = 0, eAll = 0, eCheapAll = 0;
            int nFortress = 0, nBastion = 0, nBoth = 0;
            for (int i = 0; i < nCheap; ++i) {
                const auto s = static_cast<std::int64_t>(rng());
                const auto st = world::SpeedrunSeedSearch::probeStages(s, 0, false);
                cVillage += st.villageSmith; cTemple += st.desertTemple;
                cPortal += st.ruinedPortal; cStrong += st.stronghold;
                if (i < nExp) {
                    const auto st2 = world::SpeedrunSeedSearch::probeStages(s, 0, true);
                    eLava += st2.lavaPool; eChest += st2.ironChest;
                    const bool cheapAll = st2.villageSmith && st2.desertTemple &&
                        st2.ruinedPortal || (st2.villageSmith && st2.ruinedPortal);
                    eCheapAll += cheapAll;
                    eAll += st2.lavaPool && st2.ironChest &&
                            (st2.desertTemple || st2.ruinedPortal || st2.villageSmith) &&
                            st2.villageSmith && st2.stronghold;
                }
            }
            for (int i = 0; i < nNether; ++i) {
                const auto s = static_cast<std::int64_t>(rng());
                const auto st = world::SpeedrunSeedSearch::probeStages(0, s, false);
                nFortress += st.fortress; nBastion += st.bastion;
                nBoth += st.fortress && st.bastion;
            }
            std::fprintf(stderr,
                "[seedstats] overworld n=%d: village+smith=%d temple=%d portal=%d stronghold=%d\n",
                nCheap, cVillage, cTemple, cPortal, cStrong);
            std::fprintf(stderr,
                "[seedstats] overworld expensive n=%d: lava=%d ironChest=%d jointCheap=%d jointExp=%d\n",
                nExp, eLava, eChest, eCheapAll, eAll);
            std::fprintf(stderr,
                "[seedstats] nether n=%d: fortress=%d bastion=%d both=%d\n",
                nNether, nFortress, nBastion, nBoth);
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
