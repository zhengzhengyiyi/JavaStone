#include "client/MainArguments.h"
#include "client/MovementSimTest.h"
#include "util/CrashReport.h"
#include "util/JavastonePak.h"
#include "util/Logger.h"
#include "client/MinecraftClient.h"
#include "server/DedicatedServer.h"
#include "server/command/CommandSuggestion.h"
#include "world/ChunkSerializer.h"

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
        util::installCrashHandlers("javastone/logs");
        // Initialize command system first so suggestions can read the registry
        server::command::CommandManager::init();
        server::command::CommandSuggestionRegistry::getInstance().initializeDefaults();

        if (hasFlag(argc, argv, "server")) {
            return runDedicatedServer(argc, argv);
        }
        if (hasFlag(argc, argv, "movement-test")) {
            return client::runMovementTest();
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
