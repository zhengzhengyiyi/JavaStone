#pragma once
#include <GLFW/glfw3.h>

#include <unordered_set>
#include <vector>
#include <string>

namespace Render {

class Window {
public:
    Window(int width, int height, const char* title, bool fullscreen = false);
    ~Window();

    bool shouldClose() const;
    void getFramebufferSize(int& width, int& height) const;
    void getWindowSize(int& width, int& height) const;
    void getCursorPosition(double& x, double& y) const;
    void getMouseDelta(double& deltaX, double& deltaY);
    void setCursorLocked(bool locked);
    bool isCursorLocked() const;
    bool isMouseButtonDown(int button) const;
    bool isKeyDown(int key) const;
    std::vector<int> consumeKeyPresses();
    std::string consumeCharacterInput();
    double consumeScrollDelta();
    void requestClose();
    void setVSync(bool enabled);
    void swapBuffers();
    void pollEvents();

    // Process-wide access for GUI screens that have no Window reference:
    // polls the most recently created window's key state on the main thread.
    static bool isKeyDownGlobal(int key);
    static bool isControlDown();
    static std::string getClipboardText();
    static void setClipboardText(const std::string& text);

private:
    static void onKey(GLFWwindow* window, int key, int scanCode, int action, int modifiers);
    static void onCharacter(GLFWwindow* window, unsigned int codepoint);
    static void onScroll(GLFWwindow* window, double xOffset, double yOffset);
    static void onMouseButton(GLFWwindow* window, int button, int action, int modifiers);
    static void onFocus(GLFWwindow* window, int focused);

    GLFWwindow* m_window;
    bool cursorLocked_ = false;
    bool hasCursorSample_ = false;
    double previousCursorX_ = 0.0;
    double previousCursorY_ = 0.0;
    std::vector<int> keyPresses_;
    std::string characterInput_;
    double scrollDelta_ = 0.0;
    // Modifier state from the most recent input event's bitmask. Unlike
    // glfwGetKey's cached state, this stays accurate when the OS consumes
    // a modifier release (e.g. macOS system shortcuts like Cmd+Shift+5).
    int modifiers_ = 0;
    // Held-key set maintained from key callback press/release events.
    // glfwGetKey reports modifier keys unreliably on macOS (Shift presses
    // get swallowed, especially with the cursor captured), so isKeyDown
    // consults this set — it also keeps LEFT/RIGHT_SHIFT distinct, which
    // the shared modifier bitmask cannot.
    std::unordered_set<int> keysDown_;
};

}
