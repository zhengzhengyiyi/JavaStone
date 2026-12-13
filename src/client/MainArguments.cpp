#include "client/MainArguments.h"

#include <algorithm>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace Client {
namespace {

int parseInteger(const std::string& value, const std::string& option) {
    try {
        std::size_t parsed = 0;
        const int result = std::stoi(value, &parsed);
        if (parsed != value.size()) throw std::invalid_argument("trailing characters");
        return result;
    } catch (const std::exception&) {
        throw std::invalid_argument("Invalid integer for --" + option + ": " + value);
    }
}

}

std::string generateDefaultUsername() {
    // Random-looking but generated once per launch; MinecraftClient persists
    // the chosen value in options.txt so the offline-mode UUID (and the
    // playerdata save file) stays stable across restarts.
    static std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> suffix(0, 999);
    std::ostringstream out;
    out << "Player" << std::setw(3) << std::setfill('0') << suffix(rng);
    return out.str();
}

MainArguments MainArguments::parse(int argc, char* argv[]) {
    MainArguments result;
    const std::vector<std::string> valueOptions = {
        "gameDir", "assetsDir", "resourcePackDir", "proxyHost", "proxyPort", "proxyUser",
        "proxyPass", "username", "uuid", "accessToken", "version", "width", "height",
        "fullscreenWidth", "fullscreenHeight", "userProperties", "profileProperties",
        "assetIndex", "userType", "versionType", "remotePort", "remote-port"
    };
    result.username = generateDefaultUsername();

    bool hasAccessToken = false;
    bool hasVersion = false;
    for (int index = 1; index < argc; ++index) {
        std::string_view argument(argv[index]);
        if (argument.size() < 2 || argument.substr(0, 2) != "--") {
            result.ignoredArguments.emplace_back(argument);
            continue;
        }

        argument.remove_prefix(2);
        const std::size_t equals = argument.find('=');
        const std::string name(argument.substr(0, equals));
        std::optional<std::string> inlineValue;
        if (equals != std::string_view::npos) inlineValue = std::string(argument.substr(equals + 1));

        if (name == "fullscreen" || name == "checkGlErrors" ||
            name == "remoteControl" || name == "remote-control") {
            if (inlineValue) throw std::invalid_argument("Flag --" + name + " does not take a value");
            if (name == "fullscreen") result.fullscreen = true;
            else if (name == "remoteControl" || name == "remote-control") result.remoteControl = true;
            else result.checkGlErrors = true;
            continue;
        }

        std::optional<std::string> value = std::move(inlineValue);
        if (!value) {
            if (index + 1 >= argc || std::string_view(argv[index + 1]).substr(0, 2) == "--") {
                if (std::find(valueOptions.begin(), valueOptions.end(), name) != valueOptions.end()) {
                    throw std::invalid_argument("Missing value for --" + name);
                }
                result.ignoredArguments.emplace_back("--" + name);
                continue;
            }
            value = argv[++index];
        }

        if (name == "gameDir") result.gameDirectory = *value;
        else if (name == "assetsDir") result.assetsDirectory = *value;
        else if (name == "resourcePackDir") result.resourcePackDirectory = *value;
        else if (name == "proxyHost") result.proxyHost = *value;
        else if (name == "proxyPort") result.proxyPort = parseInteger(*value, name);
        else if (name == "remotePort" || name == "remote-port") result.remoteControlPort = parseInteger(*value, name);
        else if (name == "proxyUser") result.proxyUser = *value;
        else if (name == "proxyPass") result.proxyPassword = *value;
        else if (name == "username") {
            result.username = *value;
            result.usernameFromArgs = true;
        }
        else if (name == "uuid") result.uuid = *value;
        else if (name == "width") result.width = parseInteger(*value, name);
        else if (name == "height") result.height = parseInteger(*value, name);
        else if (name == "fullscreenWidth") result.fullscreenWidth = parseInteger(*value, name);
        else if (name == "fullscreenHeight") result.fullscreenHeight = parseInteger(*value, name);
        else if (name == "userProperties") result.userProperties = *value;
        else if (name == "profileProperties") result.profileProperties = *value;
        else if (name == "assetIndex") result.assetIndex = *value;
        else result.ignoredArguments.emplace_back("--" + name + "=" + *value);
    }

    if (result.width <= 0 || result.height <= 0) throw std::invalid_argument("Window width and height must be positive");
    if (result.fullscreenWidth && *result.fullscreenWidth <= 0) throw std::invalid_argument("--fullscreenWidth must be positive");
    if (result.fullscreenHeight && *result.fullscreenHeight <= 0) throw std::invalid_argument("--fullscreenHeight must be positive");
    if (result.proxyPort < 1 || result.proxyPort > 65535) throw std::invalid_argument("--proxyPort must be between 1 and 65535");
    if (result.remoteControlPort < 1 || result.remoteControlPort > 65535) throw std::invalid_argument("--remotePort must be between 1 and 65535");

    return result;
}

}