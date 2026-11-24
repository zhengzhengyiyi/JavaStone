#include "render/DragonModel.h"

#include "entity/PassiveAnimalEntity.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Render {
namespace {

constexpr float kPi = 3.14159265358979323846f;
// Java model space is pixels with +Y down and the head toward -Z; our
// entity space is blocks with +Y up and +Z forward. The conversion is a
// proper 180-degree rotation about X plus a vertical offset (body center
// lands near the entity origin).
constexpr float kModelOffsetY = 32.0f;  // pixels
constexpr float kTexScale = 1.0f / 256.0f;

using Mat4 = std::array<float, 16>;     // row-major, v' = M * v

Mat4 matMul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            for (int k = 0; k < 4; ++k)
                r[row * 4 + col] += a[row * 4 + k] * b[k * 4 + col];
    return r;
}

Mat4 matTranslation(float x, float y, float z) {
    Mat4 m{};
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m[3] = x; m[7] = y; m[11] = z;
    return m;
}

Mat4 matScale(float x, float y, float z) {
    Mat4 m{};
    m[0] = x; m[5] = y; m[10] = z; m[15] = 1.0f;
    return m;
}

Mat4 matRotX(float a) {
    const float c = std::cos(a), s = std::sin(a);
    Mat4 m{};
    m[0] = 1.0f; m[5] = c; m[6] = -s; m[9] = s; m[10] = c; m[15] = 1.0f;
    return m;
}

Mat4 matRotY(float a) {
    const float c = std::cos(a), s = std::sin(a);
    Mat4 m{};
    m[0] = c; m[2] = s; m[5] = 1.0f; m[8] = -s; m[10] = c; m[15] = 1.0f;
    return m;
}

Mat4 matRotZ(float a) {
    const float c = std::cos(a), s = std::sin(a);
    Mat4 m{};
    m[0] = c; m[1] = -s; m[4] = s; m[5] = c; m[10] = 1.0f; m[15] = 1.0f;
    return m;
}

void matPoint(const Mat4& m, float x, float y, float z,
              float& ox, float& oy, float& oz) {
    ox = m[0] * x + m[1] * y + m[2] * z + m[3];
    oy = m[4] * x + m[5] * y + m[6] * z + m[7];
    oz = m[8] * x + m[9] * y + m[10] * z + m[11];
}

float wrapDegrees(double d) {
    while (d >= 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;
    return static_cast<float>(d);
}

// Same 9-float vertex layout as PassiveAnimalRenderer::appendQuad;
// legPhase < 0 marks rigid geometry.
void appendQuad(std::vector<float>& vertices,
                const std::array<std::array<float, 3>, 4>& points,
                float u0, float v0, float u1, float v1) {
    constexpr int indices[] = {0, 1, 2, 0, 2, 3};
    const float left = u0 * kTexScale;
    const float right = u1 * kTexScale;
    const float top = 1.0f - v0 * kTexScale;
    const float bottom = 1.0f - v1 * kTexScale;
    for (int index : indices) {
        const auto& point = points[index];
        const bool rightVertex = index == 1 || index == 2;
        const bool topVertex = index == 2 || index == 3;
        vertices.push_back(point[0]);
        vertices.push_back(point[1]);
        vertices.push_back(point[2]);
        vertices.push_back(rightVertex ? right : left);
        vertices.push_back(topVertex ? top : bottom);
        vertices.push_back(-1.0f);   // legPhase: rigid
        vertices.push_back(0.0f);
        vertices.push_back(0.0f);
        vertices.push_back(0.0f);
    }
}

} // namespace

DragonModel::DragonModel() {
    // Part order matches DragonEntityModel.java's render() usage.
    parts_.resize(12);
    auto& neck = parts_[0];
    neck.boxes = {
        {-5, -5, -5, 10, 10, 10, 192, 104},   // "box"
        {-1, -9, -3, 2, 4, 6, 48, 0},         // "scale"
    };
    auto& head = parts_[1];
    head.boxes = {
        {-6, -1, -24, 12, 5, 16, 176, 44},    // upperlip
        {-8, -8, -10, 16, 16, 16, 112, 30},   // upperhead
        {-5, -12, -4, 2, 4, 6, 0, 0},         // scale (mirrored in Java)
        {-5, -3, -22, 2, 2, 4, 112, 0},       // nostril (mirrored)
        {3, -12, -4, 2, 4, 6, 0, 0},          // scale
        {3, -3, -22, 2, 2, 4, 112, 0},        // nostril
    };
    head.children = {2};
    parts_[2].boxes = {{-6, 0, -16, 12, 4, 16, 176, 65}};  // jaw
    auto& body = parts_[3];
    body.boxes = {
        {-12, 0, -16, 24, 24, 64, 0, 0},      // body
        {-1, -6, -10, 2, 6, 12, 220, 53},     // scale
        {-1, -6, 10, 2, 6, 12, 220, 53},
        {-1, -6, 30, 2, 6, 12, 220, 53},
    };
    auto& wing = parts_[4];
    wing.boxes = {
        {-56, -4, -4, 56, 8, 8, 112, 88},     // bone
        {-56, 0, 2, 56, 0, 56, -56, 88},      // skin membrane
    };
    wing.children = {5};
    parts_[5].boxes = {
        {-56, -2, -2, 56, 4, 4, 112, 136},    // wingtip bone
        {-56, 0, 2, 56, 0, 56, -56, 144},     // wingtip skin
    };
    parts_[6].boxes = {{-4, -4, -4, 8, 24, 8, 112, 104}};   // frontLeg
    parts_[6].children = {7};
    parts_[7].boxes = {{-3, -1, -3, 6, 24, 6, 226, 138}};   // frontLegTip
    parts_[7].children = {8};
    parts_[8].boxes = {{-4, 0, -12, 8, 4, 16, 144, 104}};   // frontFoot
    parts_[9].boxes = {{-8, -4, -8, 16, 32, 16, 0, 0}};     // rearLeg
    parts_[9].children = {10};
    parts_[10].boxes = {{-6, -2, 0, 12, 32, 12, 196, 0}};   // rearLegTip
    parts_[10].children = {11};
    parts_[11].boxes = {{-9, 0, -20, 18, 6, 24, 112, 0}};   // rearFoot
}

void DragonModel::emitPart(int partIndex, const float* parentMatrix,
                           const Pose& pose, const std::vector<Pose>& poses,
                           std::vector<float>& vertices,
                           std::vector<LocalBox>* partBoxes) const {
    // ModelPart.render: M = parent * T(offset) * T(pivot) * Rz(roll) *
    // Ry(yaw) * Rx(pitch). All dragon parts have zero rest offset.
    Mat4 m = matMul(*reinterpret_cast<const Mat4*>(parentMatrix),
                    matTranslation(pose.pivotX, pose.pivotY, pose.pivotZ));
    m = matMul(m, matRotZ(pose.roll));
    m = matMul(m, matRotY(pose.yaw));
    m = matMul(m, matRotX(pose.pitch));

    const Part& part = parts_[partIndex];
    float loX = 0.0f, loY = 0.0f, loZ = 0.0f;
    float hiX = 0.0f, hiY = 0.0f, hiZ = 0.0f;
    bool hasBox = false;
    for (const auto& c : part.boxes) {
        const float x0 = c.x, y0 = c.y, z0 = c.z;
        const float x1 = c.x + c.w, y1 = c.y + c.h, z1 = c.z + c.d;
        // 8 corners; index bit0 = xMax, bit1 = yMax, bit2 = zMax.
        std::array<std::array<float, 3>, 8> corner{};
        for (int i = 0; i < 8; ++i) {
            const float jx = (i & 1) ? x1 : x0;
            const float jy = (i & 2) ? y1 : y0;
            const float jz = (i & 4) ? z1 : z0;
            float px, py, pz;
            matPoint(m, jx, jy, jz, px, py, pz);
            // Java pixels -> entity-local blocks (+Y up, +Z forward).
            corner[i] = {px * (1.0f / 16.0f),
                         (kModelOffsetY - py) * (1.0f / 16.0f),
                         -pz * (1.0f / 16.0f)};
            if (!hasBox) {
                loX = hiX = corner[i][0]; loY = hiY = corner[i][1];
                loZ = hiZ = corner[i][2]; hasBox = true;
            } else {
                loX = std::min(loX, corner[i][0]); hiX = std::max(hiX, corner[i][0]);
                loY = std::min(loY, corner[i][1]); hiY = std::max(hiY, corner[i][1]);
                loZ = std::min(loZ, corner[i][2]); hiZ = std::max(hiZ, corner[i][2]);
            }
        }
        const float u = static_cast<float>(c.u), v = static_cast<float>(c.v);
        const float w = static_cast<float>(c.w), h = static_cast<float>(c.h);
        const float d = static_cast<float>(c.d);
        // Java Box polygon order & UV regions; appendQuad takes
        // (uMax, vMax, uMin, vMin) — see PassiveAnimalRenderer::appendPart.
        appendQuad(vertices, {corner[5], corner[1], corner[3], corner[7]},
                   u + 2 * d + w, v + d + h, u + d + w, v + d);
        appendQuad(vertices, {corner[0], corner[4], corner[6], corner[2]},
                   u + d, v + d + h, u, v + d);
        appendQuad(vertices, {corner[5], corner[4], corner[0], corner[1]},
                   u + d + w, v + d, u + d, v);
        appendQuad(vertices, {corner[3], corner[2], corner[6], corner[7]},
                   u + d + 2 * w, v + d, u + d + w, v);
        appendQuad(vertices, {corner[1], corner[0], corner[2], corner[3]},
                   u + d + w, v + d + h, u + d, v + d);
        appendQuad(vertices, {corner[4], corner[5], corner[7], corner[6]},
                   u + 2 * d + 2 * w, v + d + h, u + 2 * d + w, v + d);
    }
    if (hasBox && partBoxes) {
        // F3+B part hitbox (Java draws EnderDragonPart bounds in green).
        partBoxes->push_back({loX, loY, loZ, hiX, hiY, hiZ});
    }
    for (int child : part.children) {
        emitPart(child, m.data(), poses[child], poses, vertices, partBoxes);
    }
}

void DragonModel::buildVertices(const entity::PassiveAnimalEntity& dragon,
                                std::vector<float>& vertices,
                                std::vector<LocalBox>* partBoxes) const {
    // Java DragonEntityModel.render, ported statement-for-statement.
    const float l = dragon.dragonFlapPhase();
    const float t = l * (kPi * 2.0f);
    const bool sitting = dragon.dragonSitting();
    const float alpha = 0.5f;   // Java partialTicks ~ mid-sample

    auto posAt = [&](int i, double& yaw, double& y) {
        dragon.dragonPosAt(i, alpha, yaw, y);
    };
    auto getY = [&](int i) {
        double yaw, y;
        posAt(i, yaw, y);
        return y;
    };
    auto getYaw = [&](int i) {
        double yaw, y;
        posAt(i, yaw, y);
        return yaw;
    };
    // method_6823: height delta between history samples (0 for i==6 and
    // when perched, where Java returns i instead).
    auto angleBetween = [&](int i, double esY, double dsY) -> float {
        if (sitting) return static_cast<float>(i);
        if (i == 6) return 0.0f;
        return static_cast<float>(esY - dsY);
    };

    double dsYaw = getYaw(6), dsY = getY(6);
    const float r = wrapDegrees(getYaw(5) - getYaw(10));
    const float s = wrapDegrees(getYaw(5) + static_cast<double>(r) / 2.0);

    // Jaw flap and body bob (Java lines 104-109).
    const float jawPitch = (std::sin(t) + 1.0f) * 0.2f;
    const float s1 = std::sin(t - 1.0f) + 1.0f;
    const float m = (s1 * s1 + s1 * 2.0f) * 0.05f;
    Mat4 global = matTranslation(0.0f, m - 2.0f, -3.0f);
    global = matMul(global, matRotX(m * 2.0f * kPi / 180.0f));

    std::vector<Pose> poses(parts_.size());
    constexpr int kNeck = 0, kHead = 1, kJaw = 2, kBody = 3;
    constexpr int kWing = 4, kWingTip = 5, kFrontLeg = 6, kFrontLegTip = 7,
                  kFrontFoot = 8, kRearLeg = 9, kRearLegTip = 10, kRearFoot = 11;

    poses[kJaw].pivotX = 0.0f; poses[kJaw].pivotY = 4.0f; poses[kJaw].pivotZ = -8.0f;
    poses[kJaw].pitch = jawPitch;
    poses[kBody].pivotX = 0.0f; poses[kBody].pivotY = 4.0f; poses[kBody].pivotZ = 8.0f;

    // Neck chain: 5 segments stepping toward the head (Java lines 110-131).
    float nx = 0.0f, ny = 20.0f, nz = -12.0f;
    for (int u = 0; u < 5; ++u) {
        const double esYaw = getYaw(5 - u);
        const double esY = getY(5 - u);
        const float v = std::cos(static_cast<float>(u) * 0.45f + t) * 0.15f;
        Pose& pose = poses[kNeck];
        pose.pivotX = nx; pose.pivotY = ny; pose.pivotZ = nz;
        pose.yaw = wrapDegrees(esYaw - dsYaw) * (kPi / 180.0f) * 1.5f;
        pose.pitch = v + angleBetween(u, esY, dsY) * (kPi / 180.0f) * 1.5f * 5.0f;
        pose.roll = -wrapDegrees(esYaw - static_cast<double>(s)) * (kPi / 180.0f) * 1.5f;
        emitPart(kNeck, global.data(), pose, poses, vertices, partBoxes);
        ny += std::sin(pose.pitch) * 10.0f;
        nz -= std::cos(pose.yaw) * std::cos(pose.pitch) * 10.0f;
        nx -= std::sin(pose.yaw) * std::cos(pose.pitch) * 10.0f;
    }

    // Head at the end of the neck chain (Java lines 132-139).
    {
        const double fsYaw = getYaw(0), fsY = getY(0);
        Pose& pose = poses[kHead];
        pose.pivotX = nx; pose.pivotY = ny; pose.pivotZ = nz;
        pose.yaw = wrapDegrees(fsYaw - dsYaw) * (kPi / 180.0f);
        pose.pitch = wrapDegrees(angleBetween(6, fsY, dsY)) * (kPi / 180.0f) * 1.5f * 5.0f;
        pose.roll = -wrapDegrees(fsYaw - static_cast<double>(s)) * (kPi / 180.0f);
        emitPart(kHead, global.data(), pose, poses, vertices, partBoxes);
    }

    // Body, wings and legs inside the bank-into-turns roll (Java
    // lines 140-166). M2 = global * T(0,1,0) * Rz(-r*1.5deg) * T(0,-1,0).
    Mat4 bodyFrame = matMul(global, matTranslation(0.0f, 1.0f, 0.0f));
    bodyFrame = matMul(bodyFrame, matRotZ(-r * 1.5f * kPi / 180.0f));
    bodyFrame = matMul(bodyFrame, matTranslation(0.0f, -1.0f, 0.0f));

    emitPart(kBody, bodyFrame.data(), poses[kBody], poses, vertices, partBoxes);
    for (int pass = 0; pass < 2; ++pass) {
        Mat4 frame = pass == 0 ? bodyFrame : matMul(bodyFrame, matScale(-1.0f, 1.0f, 1.0f));
        Pose& wing = poses[kWing];
        wing.pivotX = -12.0f; wing.pivotY = 5.0f; wing.pivotZ = 2.0f;
        wing.pitch = 0.125f - std::cos(t) * 0.2f;
        wing.yaw = 0.25f;
        wing.roll = (std::sin(t) + 0.125f) * 0.8f;
        poses[kWingTip].pivotX = -56.0f; poses[kWingTip].pivotY = 0.0f; poses[kWingTip].pivotZ = 0.0f;
        poses[kWingTip].roll = -(std::sin(t + 2.0f) + 0.5f) * 0.75f;

        poses[kRearLeg].pivotX = -16.0f; poses[kRearLeg].pivotY = 16.0f; poses[kRearLeg].pivotZ = 42.0f;
        poses[kRearLeg].pitch = 1.0f + m * 0.1f;
        poses[kRearLegTip].pivotX = 0.0f; poses[kRearLegTip].pivotY = 32.0f; poses[kRearLegTip].pivotZ = -4.0f;
        poses[kRearLegTip].pitch = 0.5f + m * 0.1f;
        poses[kRearFoot].pivotX = 0.0f; poses[kRearFoot].pivotY = 31.0f; poses[kRearFoot].pivotZ = 4.0f;
        poses[kRearFoot].pitch = 0.75f + m * 0.1f;

        poses[kFrontLeg].pivotX = -12.0f; poses[kFrontLeg].pivotY = 20.0f; poses[kFrontLeg].pivotZ = 2.0f;
        poses[kFrontLeg].pitch = 1.3f + m * 0.1f;
        poses[kFrontLegTip].pivotX = 0.0f; poses[kFrontLegTip].pivotY = 20.0f; poses[kFrontLegTip].pivotZ = -1.0f;
        poses[kFrontLegTip].pitch = -0.5f - m * 0.1f;
        poses[kFrontFoot].pivotX = 0.0f; poses[kFrontFoot].pivotY = 23.0f; poses[kFrontFoot].pivotZ = 0.0f;
        poses[kFrontFoot].pitch = 0.75f + m * 0.1f;

        emitPart(kWing, frame.data(), poses[kWing], poses, vertices, partBoxes);
        emitPart(kFrontLeg, frame.data(), poses[kFrontLeg], poses, vertices, partBoxes);
        emitPart(kRearLeg, frame.data(), poses[kRearLeg], poses, vertices, partBoxes);
    }

    // Tail chain: 12 segments trailing behind the body (Java lines
    // 169-188). x accumulates a small sine-driven pitch offset.
    float tx = 0.0f, to = 10.0f, tp = 60.0f, tn = 0.0f;
    const double tailYaw = getYaw(11), tailY = getY(11);
    for (int yi = 0; yi < 12; ++yi) {
        const double fsYaw = getYaw(12 + yi);
        const double fsY = getY(12 + yi);
        tx += std::sin(static_cast<float>(yi) * 0.45f + t) * 0.05f;
        Pose& pose = poses[kNeck];
        pose.pivotX = tn; pose.pivotY = to; pose.pivotZ = tp;
        pose.yaw = (wrapDegrees(fsYaw - tailYaw) * 1.5f + 180.0f) * (kPi / 180.0f);
        pose.pitch = tx + static_cast<float>(fsY - tailY) * (kPi / 180.0f) * 1.5f * 5.0f;
        pose.roll = wrapDegrees(fsYaw - static_cast<double>(s)) * (kPi / 180.0f) * 1.5f;
        emitPart(kNeck, global.data(), pose, poses, vertices, partBoxes);
        to += std::sin(pose.pitch) * 10.0f;
        tp -= std::cos(pose.yaw) * std::cos(pose.pitch) * 10.0f;
        tn -= std::sin(pose.yaw) * std::cos(pose.pitch) * 10.0f;
    }
}

} // namespace Render
