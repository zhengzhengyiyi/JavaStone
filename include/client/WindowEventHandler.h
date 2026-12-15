#pragma once

namespace client {

/**
 * Window event sink. Mirrors net.minecraft.client.WindowEventHandler:
 * onWindowFocusChanged(bool), onResolutionChanged() and the iconify
 * notification (Java's obfuscated method_30133, fired when the window is
 * iconified).
 */
class WindowEventHandler {
public:
    virtual ~WindowEventHandler() = default;

    virtual void onWindowFocusChanged(bool focused) = 0;
    virtual void onResolutionChanged() = 0;
    // Java method_30133 — invoked when the window becomes iconified.
    virtual void onWindowIconified() = 0;
};

} // namespace client
