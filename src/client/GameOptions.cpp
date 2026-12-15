#include "client/GameOptions.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace Client {

GameOptions::GameOptions(const std::filesystem::path& gameDirectory) {
    optionsFile_ = gameDirectory / "javastone" / "options.txt";
}

void GameOptions::load() {
    std::ifstream file(optionsFile_);
    if (!file.is_open()) {
        // File doesn't exist yet, use defaults
        return;
    }
    
    std::string line;
    while (std::getline(file, line)) {
        // Skip empty lines and comments
        if (line.empty() || line[0] == '#') continue;
        
        // Find the colon separator
        const size_t colonPos = line.find(':');
        if (colonPos == std::string::npos) continue;
        
        const std::string key = line.substr(0, colonPos);
        const std::string value = line.substr(colonPos + 1);
        
        // Parse settings based on key
        if (key == "mouseSensitivity") {
            mouseSensitivity = parseFloat(value);
        } else if (key == "fov") {
            fov = parseFloat(value);
        } else if (key == "gamma") {
            gamma = parseFloat(value);
        } else if (key == "renderDistance") {
            viewDistance = parseInt(value);
        } else if (key == "guiScale") {
            guiScale = parseInt(value);
        } else if (key == "maxFps") {
            maxFps = parseInt(value);
        } else if (key == "fullscreen") {
            fullscreen = parseBool(value);
        } else if (key == "enableVsync") {
            vsync = parseBool(value);
        } else if (key == "fancyGraphics") {
            fancyGraphics = parseBool(value);
        } else if (key == "entityShadows") {
            entityShadows = parseBool(value);
        } else if (key == "mipmapLevels") {
            mipmapLevels = parseInt(value);
        } else if (key == "dynamicLighting") {
            dynamicLighting = parseBool(value);
        } else if (key == "smoothLighting") {
            smoothLighting = parseBool(value);
        } else if (key == "skyTimeEffects") {
            skyTimeEffects = parseBool(value);
        } else if (key == "autoJump") {
            autoJump = parseBool(value);
        } else if (key == "invertYMouse") {
            invertYMouse = parseBool(value);
        } else if (key == "discrete_mouse_scroll") {
            discreteMouseScroll = parseBool(value);
        } else if (key == "chatScale") {
            chatScale = parseFloat(value);
        } else if (key == "chatWidth") {
            chatWidth = parseFloat(value);
        } else if (key == "chatHeightUnfocused") {
            chatHeightUnfocused = parseFloat(value);
        } else if (key == "chatHeightFocused") {
            chatHeightFocused = parseFloat(value);
        } else if (key == "chatOpacity") {
            chatOpacity = parseFloat(value);
        } else if (key == "textBackgroundOpacity") {
            textBackgroundOpacity = parseFloat(value);
        } else if (key == "showSubtitles") {
            showSubtitles = parseBool(value);
        } else if (key == "advancedItemTooltips") {
            advancedItemTooltips = parseBool(value);
        } else if (key == "heldItemTooltips") {
            heldItemTooltips = parseBool(value);
        } else if (key == "realmsNotifications") {
            realmsNotifications = parseBool(value);
        } else if (key == "reducedDebugInfo") {
            reducedDebugInfo = parseBool(value);
        } else if (key == "autoSuggestions") {
            autoSuggestions = parseBool(value);
        } else if (key == "chatColors") {
            chatColors = parseBool(value);
        } else if (key == "chatLinks") {
            chatLinks = parseBool(value);
        } else if (key == "chatLinksPrompt") {
            chatLinksPrompt = parseBool(value);
        } else if (key == "forceUnicodeFont") {
            forceUnicodeFont = parseBool(value);
        } else if (key == "bobView") {
            bobView = parseBool(value);
        } else if (key == "backgroundForChatOnly") {
            backgroundForChatOnly = parseBool(value);
        } else if (key == "lang") {
            language = value;
        } else if (key == "playerName") {
            playerName = value;
        } else if (key == "fullscreenResolution") {
            fullscreenResolution = value;
        } else if (key == "overrideWidth") {
            overrideWidth = parseInt(value);
        } else if (key == "overrideHeight") {
            overrideHeight = parseInt(value);
        } else if (key == "key.forward") {
            keyForward = parseInt(value);
        } else if (key == "key.back") {
            keyBack = parseInt(value);
        } else if (key == "key.left") {
            keyLeft = parseInt(value);
        } else if (key == "key.right") {
            keyRight = parseInt(value);
        } else if (key == "key.jump") {
            keyJump = parseInt(value);
        } else if (key == "key.sneak") {
            keySneak = parseInt(value);
        } else if (key == "key.sprint") {
            keySprint = parseInt(value);
        } else if (key == "key.inventory") {
            keyInventory = parseInt(value);
        }
    }
}

void GameOptions::save() {
    // Ensure directory exists
    const std::filesystem::path optionsDir = optionsFile_.parent_path();
    if (!std::filesystem::exists(optionsDir)) {
        std::filesystem::create_directories(optionsDir);
    }
    
    std::ofstream file(optionsFile_);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open options file for writing: " + optionsFile_.string());
    }
    
    // Save all settings
    file << "mouseSensitivity:" << mouseSensitivity << "\n";
    file << "fov:" << fov << "\n";
    file << "gamma:" << gamma << "\n";
    file << "renderDistance:" << viewDistance << "\n";
    file << "guiScale:" << guiScale << "\n";
    file << "maxFps:" << maxFps << "\n";
    file << "fullscreen:" << (fullscreen ? "true" : "false") << "\n";
    file << "enableVsync:" << (vsync ? "true" : "false") << "\n";
    file << "fancyGraphics:" << (fancyGraphics ? "true" : "false") << "\n";
    file << "entityShadows:" << (entityShadows ? "true" : "false") << "\n";
    file << "mipmapLevels:" << mipmapLevels << "\n";
    file << "dynamicLighting:" << (dynamicLighting ? "true" : "false") << "\n";
    file << "smoothLighting:" << (smoothLighting ? "true" : "false") << "\n";
    file << "skyTimeEffects:" << (skyTimeEffects ? "true" : "false") << "\n";
    file << "autoJump:" << (autoJump ? "true" : "false") << "\n";
    file << "invertYMouse:" << (invertYMouse ? "true" : "false") << "\n";
    file << "discrete_mouse_scroll:" << (discreteMouseScroll ? "true" : "false") << "\n";
    file << "chatScale:" << chatScale << "\n";
    file << "chatWidth:" << chatWidth << "\n";
    file << "chatHeightUnfocused:" << chatHeightUnfocused << "\n";
    file << "chatHeightFocused:" << chatHeightFocused << "\n";
    file << "chatOpacity:" << chatOpacity << "\n";
    file << "textBackgroundOpacity:" << textBackgroundOpacity << "\n";
    file << "showSubtitles:" << (showSubtitles ? "true" : "false") << "\n";
    file << "advancedItemTooltips:" << (advancedItemTooltips ? "true" : "false") << "\n";
    file << "heldItemTooltips:" << (heldItemTooltips ? "true" : "false") << "\n";
    file << "realmsNotifications:" << (realmsNotifications ? "true" : "false") << "\n";
    file << "reducedDebugInfo:" << (reducedDebugInfo ? "true" : "false") << "\n";
    file << "autoSuggestions:" << (autoSuggestions ? "true" : "false") << "\n";
    file << "chatColors:" << (chatColors ? "true" : "false") << "\n";
    file << "chatLinks:" << (chatLinks ? "true" : "false") << "\n";
    file << "chatLinksPrompt:" << (chatLinksPrompt ? "true" : "false") << "\n";
    file << "forceUnicodeFont:" << (forceUnicodeFont ? "true" : "false") << "\n";
    file << "bobView:" << (bobView ? "true" : "false") << "\n";
    file << "backgroundForChatOnly:" << (backgroundForChatOnly ? "true" : "false") << "\n";
    file << "lang:" << language << "\n";
    if (!playerName.empty()) {
        file << "playerName:" << playerName << "\n";
    }
    
    if (!fullscreenResolution.empty()) {
        file << "fullscreenResolution:" << fullscreenResolution << "\n";
    }
    
    if (overrideWidth > 0) {
        file << "overrideWidth:" << overrideWidth << "\n";
    }
    
    if (overrideHeight > 0) {
        file << "overrideHeight:" << overrideHeight << "\n";
    }

    // Java options.txt key.* entries (stored as GLFW key codes).
    file << "key.forward:" << keyForward << "\n";
    file << "key.back:" << keyBack << "\n";
    file << "key.left:" << keyLeft << "\n";
    file << "key.right:" << keyRight << "\n";
    file << "key.jump:" << keyJump << "\n";
    file << "key.sneak:" << keySneak << "\n";
    file << "key.sprint:" << keySprint << "\n";
    file << "key.inventory:" << keyInventory << "\n";

    file.close();
}

float GameOptions::parseFloat(const std::string& value) {
    try {
        return std::stof(value);
    } catch (const std::exception&) {
        return 0.0f;
    }
}

bool GameOptions::parseBool(const std::string& value) {
    return value == "true";
}

int GameOptions::parseInt(const std::string& value) {
    try {
        return std::stoi(value);
    } catch (const std::exception&) {
        return 0;
    }
}

}
