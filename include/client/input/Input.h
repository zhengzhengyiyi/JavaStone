#pragma once

#include "core/Types.h"

namespace client::input {

/**
 * Player movement input state. Mirrors
 * net.minecraft.client.input.Input — KeyboardInput fills it from the
 * configured key bindings each tick; other sources (touch, remote control)
 * can subclass it the same way.
 */
class Input {
public:
    float movementSideways = 0.0f;
    float movementForward = 0.0f;
    bool pressingForward = false;
    bool pressingBack = false;
    bool pressingLeft = false;
    bool pressingRight = false;
    bool jumping = false;
    bool sneaking = false;

    virtual ~Input() = default;

    // Java Input.tick(boolean slowDown): KeyboardInput rescales movement by
    // 0.3 while the sneak key is held; the base implementation is a no-op.
    virtual void tick(bool slowDown);

    // Java Input.getMovementInput -> Vec2f(movementSideways, movementForward).
    Core::Vec2 getMovementInput() const {
        return {movementSideways, movementForward};
    }

    // Java Input.hasForwardMovement.
    bool hasForwardMovement() const { return movementForward > 1.0e-5f; }
};

} // namespace client::input
