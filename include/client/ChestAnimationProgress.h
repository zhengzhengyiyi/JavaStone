#pragma once

namespace client {

/**
 * Lid-animation progress query for chest block entities. Mirrors
 * net.minecraft.client.block.ChestAnimationProgress — implemented
 * client-side by the chest block entity (Java: getAnimationProgress
 * lerps lastAnimationAngle -> animationAngle by tickDelta).
 */
class ChestAnimationProgress {
public:
    virtual ~ChestAnimationProgress() = default;

    // tickDelta is the frame's partial-tick fraction [0,1).
    virtual float getAnimationProgress(float tickDelta) const = 0;
};

} // namespace client
