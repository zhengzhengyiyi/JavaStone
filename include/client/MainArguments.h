#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Client {

struct MainArguments {
    bool fullscreen = false;
    bool checkGlErrors = false;
    int width = 854;
    int height = 480;
    std::optional<int> fullscreenWidth;
    std::optional<int> fullscreenHeight;

    std::filesystem::path gameDirectory = ".";
    std::optional<std::filesystem::path> assetsDirectory;
    std::optional<std::filesystem::path> resourcePackDirectory;
    std::optional<std::string> assetIndex;

    std::string username;
    bool usernameFromArgs = false;
    std::optional<std::string> uuid;
    std::string userProperties = "{}";
    std::string profileProperties = "{}";

    std::optional<std::string> proxyHost;
    int proxyPort = 8080;
    std::optional<std::string> proxyUser;
    std::optional<std::string> proxyPassword;

    // --remote-control [--remote-port N]: opens a localhost TCP control
    // channel for scripts/agents (see REMOTE_CONTROL.md).
    bool remoteControl = false;
    int remoteControlPort = 3000;

    std::vector<std::string> ignoredArguments;

    static MainArguments parse(int argc, char* argv[]);
};

// Default offline-mode name: "Player" + a stable-per-install 3-digit suffix.
std::string generateDefaultUsername();

}