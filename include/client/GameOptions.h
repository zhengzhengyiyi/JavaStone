#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Client {

class GameOptions {
public:
    // Graphics settings
    double mouseSensitivity = 0.5;
    int viewDistance = 12;
    int maxFps = 120;
    int guiScale = 0;
    double fov = 70.0;
    double gamma = 0.0;
    bool fullscreen = false;
    bool vsync = true;
    bool fancyGraphics = true;
    bool entityShadows = true;
    int mipmapLevels = 4;
    // Dynamic block/sky lighting (shadows). Off = flat full brightness.
    bool dynamicLighting = true;
    // Per-vertex (smooth) light gradients vs one light level per face.
    bool smoothLighting = true;
    // Sky colour + ambient light follow world time and weather.
    bool skyTimeEffects = true;
    
    // Audio settings
    double masterVolume = 1.0;
    double musicVolume = 0.7;
    double soundVolume = 1.0;
    
    // Gameplay settings
    bool autoJump = false;
    bool invertYMouse = false;
    bool discreteMouseScroll = false;
    bool holdToAttack = true;
    
    // UI settings
    double chatScale = 1.0;
    double chatWidth = 1.0;
    double chatHeightUnfocused = 0.44366195797920227;
    double chatHeightFocused = 1.0;
    double chatOpacity = 1.0;
    double textBackgroundOpacity = 0.5;
    bool showSubtitles = false;
    bool advancedItemTooltips = true;
    bool heldItemTooltips = true;
    
    // Misc settings
    bool realmsNotifications = true;
    bool reducedDebugInfo = false;
    bool autoSuggestions = true;
    bool chatColors = true;
    bool chatLinks = true;
    bool chatLinksPrompt = true;
    bool forceUnicodeFont = false;
    bool bobView = true;
    bool backgroundForChatOnly = true;
    
    // Language
    std::string language = "en_us";

    // Key bindings (GLFW key codes; -1 = unbound). Mirrors the KeyBinding
    // fields of Java's GameOptions (key.forward, key.back, ...).
    int keyForward = 87;     // GLFW_KEY_W
    int keyBack = 83;        // GLFW_KEY_S
    int keyLeft = 65;        // GLFW_KEY_A
    int keyRight = 68;       // GLFW_KEY_D
    int keyJump = 32;        // GLFW_KEY_SPACE
    int keySneak = 340;      // GLFW_KEY_LEFT_SHIFT
    int keySprint = 341;     // GLFW_KEY_LEFT_CONTROL
    int keyInventory = 69;   // GLFW_KEY_E

    // Offline-mode player name (generated once, then persisted here so the
    // derived UUID/playerdata stay stable across launches).
    std::string playerName;

    // Resource packs
    std::vector<std::string> resourcePacks;
    std::vector<std::string> incompatibleResourcePacks;
    
    // Display settings
    std::string fullscreenResolution;
    int overrideWidth = 0;
    int overrideHeight = 0;
    
    GameOptions(const std::filesystem::path& gameDirectory);
    ~GameOptions() = default;
    
    void load();
    void save();

    // gameDir/minecraft — where options.txt and per-player stats live.
    std::filesystem::path dataDirectory() const { return optionsFile_.parent_path(); }

private:
    std::filesystem::path optionsFile_;
    
    static float parseFloat(const std::string& value);
    static bool parseBool(const std::string& value);
    static int parseInt(const std::string& value);
};

}
