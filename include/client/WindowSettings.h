#pragma once

#include <string>

namespace client {

/**
 * WindowSettings represents window configuration settings.
 */
class WindowSettings {
public:
    WindowSettings() : width_(854), height_(480), fullscreen_(false), vsync_(true) {}

    int getWidth() const { return width_; }
    int getHeight() const { return height_; }
    bool isFullscreen() const { return fullscreen_; }
    bool isVsync() const { return vsync_; }

    void setWidth(int width) { width_ = width; }
    void setHeight(int height) { height_ = height; }
    void setFullscreen(bool fullscreen) { fullscreen_ = fullscreen; }
    void setVsync(bool vsync) { vsync_ = vsync; }

private:
    int width_;
    int height_;
    bool fullscreen_;
    bool vsync_;
};

} // namespace client
