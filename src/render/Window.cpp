#include "render/Window.h"
#include <GLFW/glfw3.h>

#if !defined(__APPLE__)
#include <GL/glew.h>
#endif

#include <stdexcept>
#include <utility>

namespace Render {

namespace {
GLFWwindow* g_activeWindow = nullptr;
Window* g_activeInstance = nullptr;
}

Window::Window(int width, int height, const char* title, bool fullscreen) : m_window(nullptr) {
    if (glfwInit() != GLFW_TRUE) {
        throw std::runtime_error("Failed to initialize GLFW");
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    GLFWmonitor* monitor = fullscreen ? glfwGetPrimaryMonitor() : nullptr;
    if (fullscreen && monitor) {
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        if (mode) {
            if (width <= 0) width = mode->width;
            if (height <= 0) height = mode->height;
        }
    }
    m_window = glfwCreateWindow(width, height, title, monitor, nullptr);
    if (!m_window) {
        glfwTerminate();
        throw std::runtime_error("Failed to create GLFW window");
    }
    glfwMakeContextCurrent(m_window);
#if !defined(__APPLE__)
    // GLEW must initialize against a live context before any gl* call —
    // macOS uses the system GL loader instead.
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(m_window);
        glfwTerminate();
        throw std::runtime_error("Failed to initialize GLEW");
    }
#endif
    glfwSetWindowUserPointer(m_window, this);
    glfwSetKeyCallback(m_window, &Window::onKey);
    glfwSetCharCallback(m_window, &Window::onCharacter);
    glfwSetScrollCallback(m_window, &Window::onScroll);
    glfwSetMouseButtonCallback(m_window, &Window::onMouseButton);
    glfwSetWindowFocusCallback(m_window, &Window::onFocus);
    g_activeWindow = m_window;
    g_activeInstance = this;
}

Window::~Window() {
    if (m_window) {
        if (g_activeWindow == m_window) {
            g_activeWindow = nullptr;
            g_activeInstance = nullptr;
        }
        setCursorLocked(false);
        glfwDestroyWindow(m_window);
    }
    glfwTerminate();
}

bool Window::isKeyDownGlobal(int key) {
    if (!g_activeInstance) return false;
    // Modifier keys are answered from the modifiers bitmask of the most
    // recent input event: the OS computes it live per event, while
    // glfwGetKey's cached state can stick "pressed" when a system-level
    // shortcut (e.g. macOS Cmd+Shift+5 screen recording) consumes the
    // release event. Left/right queries share the bit — callers only
    // ever test "is the modifier held".
    switch (key) {
        case GLFW_KEY_LEFT_SHIFT:
        case GLFW_KEY_RIGHT_SHIFT:
            return (g_activeInstance->modifiers_ & GLFW_MOD_SHIFT) != 0;
        case GLFW_KEY_LEFT_CONTROL:
        case GLFW_KEY_RIGHT_CONTROL:
            return (g_activeInstance->modifiers_ & GLFW_MOD_CONTROL) != 0;
        case GLFW_KEY_LEFT_ALT:
        case GLFW_KEY_RIGHT_ALT:
            return (g_activeInstance->modifiers_ & GLFW_MOD_ALT) != 0;
        case GLFW_KEY_LEFT_SUPER:
        case GLFW_KEY_RIGHT_SUPER:
            return (g_activeInstance->modifiers_ & GLFW_MOD_SUPER) != 0;
        default:
            break;
    }
    return g_activeWindow && glfwGetKey(g_activeWindow, key) == GLFW_PRESS;
}

bool Window::isControlDown() {
    // Ctrl on Windows/Linux, Cmd (Super) on macOS — text-field
    // copy/cut/paste treats both as the "control" modifier.
    return isKeyDownGlobal(GLFW_KEY_LEFT_CONTROL) || isKeyDownGlobal(GLFW_KEY_RIGHT_CONTROL) ||
           isKeyDownGlobal(GLFW_KEY_LEFT_SUPER) || isKeyDownGlobal(GLFW_KEY_RIGHT_SUPER);
}

std::string Window::getClipboardText() {
    if (!g_activeWindow) return {};
    const char* text = glfwGetClipboardString(g_activeWindow);
    return text ? std::string(text) : std::string();
}

void Window::setClipboardText(const std::string& text) {
    if (g_activeWindow) glfwSetClipboardString(g_activeWindow, text.c_str());
}

bool Window::shouldClose() const {
    return glfwWindowShouldClose(m_window);
}

void Window::getFramebufferSize(int& width, int& height) const {
    glfwGetFramebufferSize(m_window, &width, &height);
}

void Window::getWindowSize(int& width, int& height) const {
    glfwGetWindowSize(m_window, &width, &height);
}

void Window::getCursorPosition(double& x, double& y) const {
    glfwGetCursorPos(m_window, &x, &y);
}

void Window::getMouseDelta(double& deltaX, double& deltaY) {
    deltaX = 0.0;
    deltaY = 0.0;
    double cursorX = 0.0;
    double cursorY = 0.0;
    glfwGetCursorPos(m_window, &cursorX, &cursorY);
    if (!cursorLocked_) {
        hasCursorSample_ = false;
        return;
    }
    if (hasCursorSample_) {
        deltaX = cursorX - previousCursorX_;
        deltaY = cursorY - previousCursorY_;
    }
    previousCursorX_ = cursorX;
    previousCursorY_ = cursorY;
    hasCursorSample_ = true;
}

void Window::setCursorLocked(bool locked) {
    cursorLocked_ = locked;
    hasCursorSample_ = false;
    glfwSetInputMode(m_window, GLFW_CURSOR, locked ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
}

bool Window::isCursorLocked() const {
    return cursorLocked_;
}

bool Window::isMouseButtonDown(int button) const {
    return glfwGetMouseButton(m_window, button) == GLFW_PRESS;
}

bool Window::isKeyDown(int key) const {
    // Modifier keys are answered from keysDown_ (fed by key callback
    // events): glfwGetKey reports LEFT/RIGHT_SHIFT unreliably on macOS —
    // presses get swallowed, which left sneak dead — and the shared
    // modifiers_ bitmask cannot tell left from right (right Shift must
    // not sneak; only keySneak's bound key may).
    switch (key) {
        case GLFW_KEY_LEFT_SHIFT:
        case GLFW_KEY_RIGHT_SHIFT:
        case GLFW_KEY_LEFT_CONTROL:
        case GLFW_KEY_RIGHT_CONTROL:
        case GLFW_KEY_LEFT_ALT:
        case GLFW_KEY_RIGHT_ALT:
        case GLFW_KEY_LEFT_SUPER:
        case GLFW_KEY_RIGHT_SUPER:
            return keysDown_.count(key) != 0 ||
                   glfwGetKey(m_window, key) == GLFW_PRESS;
        default:
            return keysDown_.count(key) != 0 ||
                   glfwGetKey(m_window, key) == GLFW_PRESS;
    }
}

std::vector<int> Window::consumeKeyPresses() {
    std::vector<int> result;
    result.swap(keyPresses_);
    return result;
}

std::string Window::consumeCharacterInput() {
    std::string result;
    result.swap(characterInput_);
    return result;
}

double Window::consumeScrollDelta() {
    const double result = scrollDelta_;
    scrollDelta_ = 0.0;
    return result;
}

void Window::requestClose() {
    glfwSetWindowShouldClose(m_window, GLFW_TRUE);
}

void Window::setVSync(bool enabled) {
    glfwSwapInterval(enabled ? 1 : 0);
}

void Window::swapBuffers() {
    glfwSwapBuffers(m_window);
}

void Window::pollEvents() {
    glfwPollEvents();
}

void Window::onKey(GLFWwindow* window, int key, int, int action, int modifiers) {
    auto* instance = static_cast<Window*>(glfwGetWindowUserPointer(window));
    if (instance) instance->modifiers_ = modifiers;
    if (!instance) return;
    if (action == GLFW_RELEASE) {
        instance->keysDown_.erase(key);
    } else {
        // PRESS and REPEAT both mean held.
        instance->keysDown_.insert(key);
        if (action == GLFW_PRESS) instance->keyPresses_.push_back(key);
    }
}

void Window::onCharacter(GLFWwindow* window, unsigned int codepoint) {
    auto* instance = static_cast<Window*>(glfwGetWindowUserPointer(window));
    if (!instance || codepoint < 32 || codepoint == 127) return;
    // UTF-8 encode into the char stream so non-ASCII input (accents,
    // CJK, emoji) reaches text fields instead of being dropped. The
    // consumer reads bytes one at a time, reassembling the sequence.
    if (codepoint < 0x80) {
        instance->characterInput_.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800) {
        instance->characterInput_.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        instance->characterInput_.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint < 0x10000 &&
               !(codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
        instance->characterInput_.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        instance->characterInput_.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        instance->characterInput_.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint >= 0x10000 && codepoint <= 0x10FFFF) {
        instance->characterInput_.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        instance->characterInput_.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        instance->characterInput_.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        instance->characterInput_.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

void Window::onScroll(GLFWwindow* window, double, double yOffset) {
    auto* instance = static_cast<Window*>(glfwGetWindowUserPointer(window));
    if (instance) instance->scrollDelta_ += yOffset;
}

void Window::onMouseButton(GLFWwindow* window, int, int, int modifiers) {
    auto* instance = static_cast<Window*>(glfwGetWindowUserPointer(window));
    if (instance) instance->modifiers_ = modifiers;
}

void Window::onFocus(GLFWwindow* window, int focused) {
    auto* instance = static_cast<Window*>(glfwGetWindowUserPointer(window));
    // Focus loss can swallow key releases — drop the cached modifier
    // state so a held modifier can't stick "down" (same class of bug as
    // the system-shortcut case isKeyDownGlobal guards against).
    if (instance && !focused) {
        instance->modifiers_ = 0;
        instance->keysDown_.clear();
    }
}

}
