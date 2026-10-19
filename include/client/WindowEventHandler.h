#pragma once

namespace client {

/**
 * WindowEventHandler is an interface for handling window events.
 */
class WindowEventHandler {
public:
    virtual ~WindowEventHandler() = default;

    virtual void onResize(int width, int height) = 0;
    virtual void onFocusGain() = 0;
    virtual void onFocusLoss() = 0;
    virtual void onClose() = 0;
};

} // namespace client
