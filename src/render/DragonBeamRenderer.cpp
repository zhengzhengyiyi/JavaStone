#include "render/DragonBeamRenderer.h"

#include "render/ShaderProgram.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <cmath>
#include <random>

namespace Render {
namespace {

// Untextured vertex-color shader: beams are pure additive light.
constexpr const char* VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec4 color;
uniform mat4 viewProjection;
out vec4 vColor;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
    vColor = color;
}
)glsl";

constexpr const char* FRAGMENT_SHADER = R"glsl(#version 330 core
in vec4 vColor;
out vec4 fragmentColor;
void main() {
    fragmentColor = vColor;
}
)glsl";

struct Mat3 {
    float m[9] = {1,0,0, 0,1,0, 0,0,1};
};

Mat3 mul(const Mat3& a, const Mat3& b) {
    Mat3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r.m[i * 3 + j] = a.m[i * 3] * b.m[j] +
                             a.m[i * 3 + 1] * b.m[3 + j] +
                             a.m[i * 3 + 2] * b.m[6 + j];
    return r;
}

Mat3 rotX(float deg) {
    const float c = std::cos(deg * 3.14159265358979323846f / 180.0f);
    const float s = std::sin(deg * 3.14159265358979323846f / 180.0f);
    return Mat3{{1,0,0, 0,c,-s, 0,s,c}};
}
Mat3 rotY(float deg) {
    const float c = std::cos(deg * 3.14159265358979323846f / 180.0f);
    const float s = std::sin(deg * 3.14159265358979323846f / 180.0f);
    return Mat3{{c,0,s, 0,1,0, -s,0,c}};
}
Mat3 rotZ(float deg) {
    const float c = std::cos(deg * 3.14159265358979323846f / 180.0f);
    const float s = std::sin(deg * 3.14159265358979323846f / 180.0f);
    return Mat3{{c,-s,0, s,c,0, 0,0,1}};
}

} // namespace

DragonBeamRenderer::DragonBeamRenderer() = default;
DragonBeamRenderer::~DragonBeamRenderer() { shutdown(); }

void DragonBeamRenderer::initialize(const std::filesystem::path& assetRoot) {
    (void)assetRoot;
    if (program_) return;
    program_ = std::make_unique<ShaderProgram>(VERTEX_SHADER, FRAGMENT_SHADER);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    // position(3) + color(4) = 7 floats per vertex.
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    initialized_ = true;
}

void DragonBeamRenderer::render(const std::array<float, 16>& viewProjection,
                                double cameraX, double cameraY, double cameraZ,
                                double originX, double originY, double originZ,
                                float deathProgress) {
    if (!initialized_ || deathProgress <= 0.0f) return;
    const float m = std::min(1.0f, deathProgress);
    // Java: n fades the beams out over the last 20% of the animation.
    const float n = m > 0.8f ? (m - 0.8f) / 0.2f : 0.0f;
    const int beamCount = static_cast<int>((m + m * m) * 0.5f * 60.0f);
    if (beamCount <= 0) return;

    // Java Random(432) reseeds every frame -> the beam layout is fixed per
    // deathTime. mt19937 gives a different but equally random layout.
    std::mt19937 rng(432);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    // Java translate(0,-1,-2) anchors the fan just behind/below the
    // dragon's body center in model space; random rotations dominate the
    // final direction, so world-space origin ≈ body center is close enough.
    Mat3 accumulated{};
    std::vector<float> vertices;
    vertices.reserve(static_cast<size_t>(beamCount) * 9 * 7);

    // Camera-relative like every other renderer (float precision).
    const float cx = static_cast<float>(originX - cameraX);
    const float cy = static_cast<float>(originY - cameraY);
    const float cz = static_cast<float>(originZ - cameraZ);

    for (int i = 0; i < beamCount; ++i) {
        // Java's six rotatef calls accumulate on one matrix across beams.
        accumulated = mul(accumulated, rotX(unit(rng) * 360.0f));
        accumulated = mul(accumulated, rotY(unit(rng) * 360.0f));
        accumulated = mul(accumulated, rotZ(unit(rng) * 360.0f));
        accumulated = mul(accumulated, rotX(unit(rng) * 360.0f));
        accumulated = mul(accumulated, rotY(unit(rng) * 360.0f));
        accumulated = mul(accumulated, rotZ(unit(rng) * 360.0f + m * 90.0f));

        const float p = unit(rng) * 20.0f + 5.0f + n * 10.0f;  // length
        const float q = unit(rng) * 2.0f + 1.0f + n * 2.0f;    // width
        // Java fan verts: center(white, alpha 1-n), then three outer
        // magenta verts (alpha 0) at (±0.866q, p, -0.5q) and (0, p, q),
        // closed back to the first outer vert -> 3 triangles:
        // (c,o0,o1), (c,o1,o2), (c,o2,o0).
        const float outer[3][3] = {
            {-0.8660254f * q, p, -0.5f * q},
            { 0.8660254f * q, p, -0.5f * q},
            {0.0f,            p,  q},
        };
        const float local[9][3] = {
            {0,0,0}, {outer[0][0],outer[0][1],outer[0][2]}, {outer[1][0],outer[1][1],outer[1][2]},
            {0,0,0}, {outer[1][0],outer[1][1],outer[1][2]}, {outer[2][0],outer[2][1],outer[2][2]},
            {0,0,0}, {outer[2][0],outer[2][1],outer[2][2]}, {outer[0][0],outer[0][1],outer[0][2]},
        };
        const float centerA = 1.0f - n;
        for (int v = 0; v < 9; ++v) {
            const float lx = local[v][0], ly = local[v][1], lz = local[v][2];
            // Apply accumulated rotation (column-major m[col*3+row]).
            const float wx = accumulated.m[0] * lx + accumulated.m[3] * ly + accumulated.m[6] * lz;
            const float wy = accumulated.m[1] * lx + accumulated.m[4] * ly + accumulated.m[7] * lz;
            const float wz = accumulated.m[2] * lx + accumulated.m[5] * ly + accumulated.m[8] * lz;
            const bool isCenter = (v % 3) == 0;
            vertices.push_back(cx + wx);
            vertices.push_back(cy + wy);
            vertices.push_back(cz + wz);
            // Java: center = white @ (1-n); outer = magenta @ 0.
            vertices.push_back(1.0f);
            vertices.push_back(isCenter ? 1.0f : 0.0f);
            vertices.push_back(1.0f);
            vertices.push_back(isCenter ? centerA : 0.0f);
        }
    }

    if (vertices.empty()) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);   // Java: additive light beams
    glDisable(GL_CULL_FACE);
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0,
                 static_cast<GLsizei>(vertices.size() / 7));
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

void DragonBeamRenderer::shutdown() {
    program_.reset();
    if (vertexBuffer_ != 0) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
    initialized_ = false;
}

} // namespace Render
