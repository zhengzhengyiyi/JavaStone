#include "client/input/KeyboardInput.h"

namespace client::input {

KeyboardInput::KeyboardInput(Client::GameOptions& options,
                             std::function<bool(int)> isKeyDown)
    : options_(options), isKeyDown_(std::move(isKeyDown)) {}

void KeyboardInput::tick(bool slowDown) {
    // Java KeyboardInput.tick: unbound keys (-1) never report pressed.
    // The parameter is Java's `bl` slow-down flag, not the sneaking state —
    // naming it `sneaking` shadowed the Input::sneaking member so the held
    // state never reached ClientPlayerEntity.setInput.
    const auto pressed = [this](int key) {
        return key >= 0 && isKeyDown_(key);
    };
    pressingForward = pressed(options_.keyForward);
    pressingBack = pressed(options_.keyBack);
    pressingLeft = pressed(options_.keyLeft);
    pressingRight = pressed(options_.keyRight);

    movementForward = pressingForward == pressingBack
        ? 0.0f
        : (pressingForward ? 1.0f : -1.0f);
    movementSideways = pressingLeft == pressingRight
        ? 0.0f
        : (pressingLeft ? 1.0f : -1.0f);
    jumping = pressed(options_.keyJump);
    sneaking = pressed(options_.keySneak);

    if (slowDown) {
        movementSideways *= 0.3f;
        movementForward *= 0.3f;
    }
}

} // namespace client::input
