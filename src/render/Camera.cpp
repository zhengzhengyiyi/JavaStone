#include "render/Camera.h"

#include <algorithm>
#include <cmath>

namespace Render {
namespace {

using Vector3 = std::array<float, 3>;

float dot(const Vector3& first, const Vector3& second) {
    return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
}

Vector3 cross(const Vector3& first, const Vector3& second) {
    return {first[1] * second[2] - first[2] * second[1],
            first[2] * second[0] - first[0] * second[2],
            first[0] * second[1] - first[1] * second[0]};
}

Vector3 normalize(const Vector3& value) {
    const float length = std::sqrt(dot(value, value));
    if (length == 0.0f) return {0.0f, 0.0f, 0.0f};
    return {value[0] / length, value[1] / length, value[2] / length};
}

Camera::Matrix4 multiply(const Camera::Matrix4& first, const Camera::Matrix4& second) {
    Camera::Matrix4 result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int index = 0; index < 4; ++index) {
                result[column * 4 + row] += first[index * 4 + row] * second[column * 4 + index];
            }
        }
    }
    return result;
}

}

Camera::Matrix4 Camera::makeViewRotation(float yawDegrees, float pitchDegrees) {
    constexpr float pi = 3.14159265358979323846f;
    const float yaw = yawDegrees * pi / 180.0f;
    const float pitch = pitchDegrees * pi / 180.0f;
    const float horizontalScale = std::cos(pitch);
    const Vector3 forward = normalize({-std::sin(yaw) * horizontalScale,
                                       -std::sin(pitch),
                                       std::cos(yaw) * horizontalScale});
    const Vector3 side = normalize({-std::cos(yaw), 0.0f, -std::sin(yaw)});
    const Vector3 up = cross(side, forward);
    // Rotation-only view matrix: the camera translation is applied in the
    // vertex shader as (worldPos - camPosHi - camPosLo) so all shader math
    // stays in small magnitudes. Baking -eye (~1e6 at far coords) into this
    // float32 matrix was the source of the distance shimmer/shake.
    return {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
}

Camera::Matrix4 Camera::makeViewProjection(float aspect, double eyeX, double eyeY, double eyeZ,
                                           float yawDegrees, float pitchDegrees, float fovDegrees) {
    (void)eyeX; (void)eyeY; (void)eyeZ;
    return multiply(makeProjection(aspect, fovDegrees),
                    makeViewRotation(yawDegrees, pitchDegrees));
}

Camera::Matrix4 Camera::makeProjection(float aspect, float fovDegrees) {
    constexpr float pi = 3.14159265358979323846f;
    constexpr float nearPlane = 0.1f;
    constexpr float farPlane = 300.0f;
    const float safeAspect = std::max(aspect, 0.01f);
    const float clampedFov = std::clamp(fovDegrees, 1.0f, 179.0f);
    const float focalLength = 1.0f / std::tan(clampedFov * pi / 360.0f);
    return {
        focalLength / safeAspect, 0.0f, 0.0f, 0.0f,
        0.0f, focalLength, 0.0f, 0.0f,
        0.0f, 0.0f, (farPlane + nearPlane) / (nearPlane - farPlane), -1.0f,
        0.0f, 0.0f, (2.0f * farPlane * nearPlane) / (nearPlane - farPlane), 0.0f
    };
}

}