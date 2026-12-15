#pragma once

#include "client/GameOptions.h"
#include "client/input/Input.h"

#include <functional>

namespace client::input {

/**
 * Keyboard-driven Input. Mirrors
 * net.minecraft.client.input.KeyboardInput: each tick it polls the
 * GameOptions key bindings and derives the movement axes.
 */
class KeyboardInput final : public Input {
public:
    // isKeyDown queries the bound GLFW key's held state (Window::isKeyDown
    // semantics, with any client-side swallow filtering applied by caller).
    KeyboardInput(Client::GameOptions& options,
                  std::function<bool(int)> isKeyDown);

    void tick(bool sneaking) override;

private:
    Client::GameOptions& options_;
    std::function<bool(int)> isKeyDown_;
};

} // namespace client::input
