#pragma once
#include <GLFW/glfw3.h>

#include <vector>

namespace Render {

class Window {
public:
    Window(int width, int height, const char* title, bool fullscreen = false);
    ~Window();

    bool shouldClose() const;
    void getFramebufferSize(int& width, int& height) const;
    void getWindowSize(int& width, int& height) const;
    void getCursorPosition(double& x, double& y) const;
    bool isMouseButtonDown(int button) const;
    std::vector<int> consumeKeyPresses();
    void requestClose();
    void swapBuffers();
    void pollEvents();

private:
    static void onKey(GLFWwindow* window, int key, int scanCode, int action, int modifiers);

    GLFWwindow* m_window;
    std::vector<int> keyPresses_;
};

}
