#pragma once

#include <optional>

namespace client {

/**
 * Initial window configuration. Mirrors
 * net.minecraft.client.WindowSettings: width/height, optional fullscreen
 * video-mode size and the fullscreen flag. (VSync lives in GameOptions,
 * same as Java's enableVsync option.)
 */
class WindowSettings {
public:
    WindowSettings() = default;
    WindowSettings(int width, int height,
                   std::optional<int> fullscreenWidth,
                   std::optional<int> fullscreenHeight,
                   bool fullscreen)
        : width_(width), height_(height),
          fullscreenWidth_(fullscreenWidth), fullscreenHeight_(fullscreenHeight),
          fullscreen_(fullscreen) {}

    int width() const { return width_; }
    int height() const { return height_; }
    std::optional<int> fullscreenWidth() const { return fullscreenWidth_; }
    std::optional<int> fullscreenHeight() const { return fullscreenHeight_; }
    bool fullscreen() const { return fullscreen_; }

private:
    int width_ = 854;
    int height_ = 480;
    std::optional<int> fullscreenWidth_;
    std::optional<int> fullscreenHeight_;
    bool fullscreen_ = false;
};

} // namespace client
