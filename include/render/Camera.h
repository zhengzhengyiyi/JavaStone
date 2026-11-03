#pragma once

#include <array>

namespace Render {

class Camera {
public:
    using Matrix4 = std::array<float, 16>;

    static Matrix4 makeViewProjection(float aspect, double eyeX, double eyeY, double eyeZ,
                                      float yawDegrees, float pitchDegrees, float fovDegrees = 70.0f);
};

}