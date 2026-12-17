#pragma once

#include <array>

namespace Render {

// Double-single camera offset for camera-relative rendering: shaders
// compute worldPos - hi - lo so every intermediate stays small even at
// world coords ~1e6 where float32 alone can't resolve sub-block detail
// (the source of the far-distance vertex shimmer).
struct CameraOffset {
    float hi[3] = {0.0f, 0.0f, 0.0f};
    float lo[3] = {0.0f, 0.0f, 0.0f};
};

inline CameraOffset cameraOffset(double x, double y, double z) {
    CameraOffset o;
    const double v[3] = {x, y, z};
    for (int i = 0; i < 3; ++i) {
        o.hi[i] = static_cast<float>(v[i]);
        o.lo[i] = static_cast<float>(v[i] - static_cast<double>(o.hi[i]));
    }
    return o;
}

class Camera {
public:
    using Matrix4 = std::array<float, 16>;

    static Matrix4 makeViewProjection(float aspect, double eyeX, double eyeY, double eyeZ,
                                      float yawDegrees, float pitchDegrees, float fovDegrees = 70.0f);
    static Matrix4 makeProjection(float aspect, float fovDegrees = 70.0f);
    // Rotation-only view matrix (no translation) — the modelView half of
    // makeViewProjection, exposed for sky-element passes that compose
    // additional rotations on top (Java WorldRenderer.renderSky).
    static Matrix4 makeViewRotation(float yawDegrees, float pitchDegrees);
};

}