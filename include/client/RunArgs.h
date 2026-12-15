#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "client/WindowSettings.h"

namespace client {

/**
 * Launch-time context record passed to the client. Mirrors
 * net.minecraft.client.RunArgs: Network (session), WindowSettings,
 * Directories, Game flags and AutoConnect.
 */
struct RunArgs {
    struct Network {
        // Java Session (username/uuid/access token). We run offline, so this
        // carries the generated player name + derived UUID instead.
        std::string username;
        std::string uuid;
        // Java PropertyMaps (user properties / profile properties) and the
        // JDK proxy — unused offline; kept for parity.
        bool multiplayerEnabled = true;
    };

    struct Directories {
        std::filesystem::path runDir;
        std::filesystem::path resourcePackDir;
        std::filesystem::path assetDir;
        // Java assetIndex selects a versioned asset index; null = direct dir.
        std::optional<std::string> assetIndex;
    };

    struct Game {
        bool demo = false;
        std::string version;
        std::string versionType;
        bool multiplayerDisabled = false;
        bool onlineChatDisabled = false;
    };

    struct AutoConnect {
        std::optional<std::string> serverAddress;
        int serverPort = 25565;
    };

    Network network;
    WindowSettings windowSettings;
    Directories directories;
    Game game;
    std::optional<AutoConnect> autoConnect;
};

} // namespace client
