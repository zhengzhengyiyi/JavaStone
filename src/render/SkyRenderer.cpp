#include "render/SkyRenderer.h"

#include "render/ShaderProgram.h"
#include "render/TextureManager.h"
#include "block/Blocks.h"
#include "block/BlockClass.h"
#include "network/Packets.h"
#include "world/gen/BiomeRegistry.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace Render {
namespace {

constexpr float kPi = 3.14159265358979323846f;

// Column-major 4x4 helpers matching Camera::Matrix4 storage
// (element [col*4+row]) and Java Matrix4f post-multiplication order.
using Mat4 = Camera::Matrix4;

Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i < 4; ++i)
                r[c * 4 + row] += a[i * 4 + row] * b[c * 4 + i];
    return r;
}

Mat4 rotateX(float deg) {
    const float r = deg * kPi / 180.0f, c = std::cos(r), s = std::sin(r);
    return {1,0,0,0,  0,c,s,0,  0,-s,c,0,  0,0,0,1};
}
Mat4 rotateY(float deg) {
    const float r = deg * kPi / 180.0f, c = std::cos(r), s = std::sin(r);
    return {c,0,-s,0,  0,1,0,0,  s,0,c,0,  0,0,0,1};
}
Mat4 rotateZ(float deg) {
    const float r = deg * kPi / 180.0f, c = std::cos(r), s = std::sin(r);
    return {c,s,0,0,  -s,c,0,0,  0,0,1,0,  0,0,0,1};
}
Mat4 translate(float x, float y, float z) {
    Mat4 m{};
    m[0]=m[5]=m[10]=m[15]=1.0f;
    m[12]=x; m[13]=y; m[14]=z;
    return m;
}
Mat4 scale(float x, float y, float z) {
    Mat4 m{};
    m[0]=x; m[5]=y; m[10]=z; m[15]=1.0f;
    return m;
}

// java.util.Random — 48-bit LCG, same as BlockRenderer's JavaRandom plus
// nextDouble/nextGaussian for the snow-flake jitter and star rotation.
struct JavaRandom {
    std::uint64_t seed = 0;
    double spareGaussian = 0.0;
    bool hasSpare = false;
    explicit JavaRandom(std::int64_t s) { setSeed(s); }
    void setSeed(std::int64_t s) {
        seed = (static_cast<std::uint64_t>(s) ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1);
        hasSpare = false;
    }
    std::uint32_t next(int bits) {
        seed = (seed * 0x5DEECE66DULL + 0xBULL) & ((1ULL << 48) - 1);
        return static_cast<std::uint32_t>(seed >> (48 - bits));
    }
    float nextFloat() { return next(24) * (1.0f / 16777216.0f); }
    double nextDouble() {
        return ((static_cast<std::uint64_t>(next(26)) << 27) + next(27)) /
               static_cast<double>(1ULL << 53);
    }
    double nextGaussian() {
        if (hasSpare) { hasSpare = false; return spareGaussian; }
        double v1, v2, s;
        do {
            v1 = 2.0 * nextDouble() - 1.0;
            v2 = 2.0 * nextDouble() - 1.0;
            s = v1 * v1 + v2 * v2;
        } while (s >= 1.0 || s == 0.0);
        const double mult = std::sqrt(-2.0 * std::log(s) / s);
        spareGaussian = v2 * mult;
        hasSpare = true;
        return v1 * mult;
    }
};

// DimensionType.method_28528 — sky angle in [0,1).
double skyAngle(double timeOfDayTicks) {
    double d = std::fmod(timeOfDayTicks / 24000.0 - 0.25, 1.0);
    if (d < 0.0) d += 1.0;
    const double e = 0.5 - std::cos(d * kPi) / 2.0;
    return (d * 2.0 + e) / 3.0;
}

// DimensionType.method_28531 — moon phase 0..7 from unbounded timeOfDay.
int moonPhase(double totalTimeTicks) {
    const std::int64_t days = static_cast<std::int64_t>(totalTimeTicks / 24000.0);
    return static_cast<int>((days % 8 + 8) % 8);
}

// ClientWorld.method_23787 — star field brightness 0..0.5.
float starBrightness(double skyA) {
    float h = 1.0f - (std::cos(static_cast<float>(skyA) * 2.0f * kPi) * 2.0f + 0.25f);
    h = std::clamp(h, 0.0f, 1.0f);
    return h * h * 0.5f;
}

// SkyProperties.Overworld.getSkyColor — dawn/dusk band rgba, or false when
// the sun is outside the band (|cos(skyAngle*2pi)| > 0.4).
bool skyBandColor(double skyA, float out[4]) {
    const float g = std::cos(static_cast<float>(skyA) * 2.0f * kPi);
    if (g < -0.4f || g > 0.4f) return false;
    const float i = (g - 0.0f) / 0.4f * 0.5f + 0.5f;
    float j = 1.0f - (1.0f - std::sin(i * kPi)) * 0.99f;
    j *= j;
    out[0] = i * 0.3f + 0.7f;
    out[1] = i * i * 0.7f + 0.2f;
    out[2] = i * i * 0.0f + 0.2f;
    out[3] = j;
    return true;
}

// ClientWorld.getCloudsColor.
std::array<float, 3> cloudsColor(double skyA, float rain, float thunder) {
    float g = std::cos(static_cast<float>(skyA) * 2.0f * kPi) * 2.0f + 0.5f;
    g = std::clamp(g, 0.0f, 1.0f);
    float h = 1.0f, i = 1.0f, j = 1.0f;
    if (rain > 0.0f) {
        const float l = (h * 0.3f + i * 0.59f + j * 0.11f) * 0.6f;
        const float m = 1.0f - rain * 0.95f;
        h = h * m + l * (1.0f - m);
        i = i * m + l * (1.0f - m);
        j = j * m + l * (1.0f - m);
    }
    h *= g * 0.9f + 0.1f;
    i *= g * 0.9f + 0.1f;
    j *= g * 0.85f + 0.15f;
    // Java getThunderGradient = thunderGradient * rainGradient.
    const float t = thunder * rain;
    if (t > 0.0f) {
        const float m = (h * 0.3f + i * 0.59f + j * 0.11f) * 0.2f;
        const float n = 1.0f - t * 0.95f;
        h = h * n + m * (1.0f - n);
        i = i * n + m * (1.0f - n);
        j = j * n + m * (1.0f - n);
    }
    return {h, i, j};
}

constexpr const char* VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 texCoord;
layout (location = 2) in vec4 color;
uniform mat4 mvp;
uniform vec4 tint;
out vec2 vTexCoord;
out vec4 vColor;
void main() {
    gl_Position = mvp * vec4(position, 1.0);
    vTexCoord = texCoord;
    vColor = color * tint;
}
)glsl";

constexpr const char* FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 vTexCoord;
in vec4 vColor;
uniform sampler2D tex;
out vec4 fragmentColor;
void main() {
    fragmentColor = texture(tex, vTexCoord) * vColor;
}
)glsl";

// 9 floats per vertex: position(3) + uv(2) + color(4).
constexpr int kFloatsPerVertex = 9;

void appendVertex(std::vector<float>& out, float x, float y, float z,
                  float u, float v, const float c[4]) {
    out.push_back(x); out.push_back(y); out.push_back(z);
    out.push_back(u); out.push_back(v);
    out.push_back(c[0]); out.push_back(c[1]); out.push_back(c[2]); out.push_back(c[3]);
}

} // namespace

SkyRenderer::SkyRenderer() = default;
SkyRenderer::~SkyRenderer() { shutdown(); }

void SkyRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    program_ = std::make_unique<ShaderProgram>(VERTEX_SHADER, FRAGMENT_SHADER);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    textures_->loadTexture("minecraft/textures/environment/sun.png");
    textures_->loadTexture("minecraft/textures/environment/moon_phases.png");
    textures_->loadTexture("minecraft/textures/environment/end_sky.png");
    textures_->loadTexture("minecraft/textures/environment/clouds.png");
    textures_->loadTexture("minecraft/textures/environment/rain.png");
    textures_->loadTexture("minecraft/textures/environment/snow.png");
    // Java samples these with unbounded UVs (end_sky 0..16, rain/snow u
    // jitter past 1.0) relying on GL_REPEAT; TextureManager defaults to
    // CLAMP so re-set the wrap on just these.
    for (const char* path : {
             "minecraft/textures/environment/end_sky.png",
             "minecraft/textures/environment/rain.png",
             "minecraft/textures/environment/snow.png"}) {
        if (const auto* t = textures_->getTexture(path)) {
            glBindTexture(GL_TEXTURE_2D, t->getId());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
    }

    startTime_ = std::chrono::steady_clock::now();

    // 1x1 white texture for untextured elements (stars, glow, dark sky).
    {
        const std::uint8_t px[4] = {255, 255, 255, 255};
        glGenTextures(1, &whiteTexture_);
        glBindTexture(GL_TEXTURE_2D, whiteTexture_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }

    // Java WorldRenderer constructor: 32x32 radial table for weather.
    for (int i = 0; i < 32; ++i) {
        for (int j = 0; j < 32; ++j) {
            const float f = static_cast<float>(j) - 16.0f;
            const float g = static_cast<float>(i) - 16.0f;
            const float h = std::sqrt(f * f + g * g);
            weatherDirX_[i * 32 + j] = -g / h;
            weatherDirZ_[i * 32 + j] = f / h;
        }
    }

    // Java renderStars: 1500 quads from Random(10842) on a radius-100
    // sphere, each a small tangent-plane quad.
    {
        JavaRandom random(10842);
        std::vector<float> verts;
        verts.reserve(1500 * 4 * kFloatsPerVertex);
        const float white[4] = {1, 1, 1, 1};
        for (int i = 0; i < 1500; ++i) {
            double d = random.nextFloat() * 2.0 - 1.0;
            double e = random.nextFloat() * 2.0 - 1.0;
            double f = random.nextFloat() * 2.0 - 1.0;
            const double g = 0.15 + random.nextFloat() * 0.1;
            double h = d * d + e * e + f * f;
            if (!(h < 1.0) || !(h > 0.01)) continue;
            h = 1.0 / std::sqrt(h);
            d *= h; e *= h; f *= h;
            const double j = d * 100.0, k = e * 100.0, l = f * 100.0;
            const double m = std::atan2(d, f);
            const double n = std::sin(m), o = std::cos(m);
            const double p = std::atan2(std::sqrt(d * d + f * f), e);
            const double q = std::sin(p), r = std::cos(p);
            const double s = random.nextDouble() * kPi * 2.0;
            const double t = std::sin(s), u = std::cos(s);
            float quad[4][3];
            for (int v = 0; v < 4; ++v) {
                const double x = static_cast<double>((v & 2) - 1) * g;
                const double y = static_cast<double>(((v + 1) & 2) - 1) * g;
                const double aa = x * u - y * t;
                const double ab = y * u + x * t;
                const double ad = aa * q;
                const double ae = -aa * r;
                const double af = ae * n - ab * o;
                const double ah = ab * n + ae * o;
                quad[v][0] = static_cast<float>(j + af);
                quad[v][1] = static_cast<float>(k + ad);
                quad[v][2] = static_cast<float>(l + ah);
            }
            // QUADS -> two triangles.
            for (int tri = 0; tri < 6; ++tri) {
                static const int order[6] = {0, 1, 2, 0, 2, 3};
                const int idx = order[tri];
                appendVertex(verts, quad[idx][0], quad[idx][1], quad[idx][2],
                             0.0f, 0.0f, white);
            }
        }
        starCount_ = static_cast<std::uint32_t>(verts.size() / kFloatsPerVertex);
        glGenVertexArrays(1, &starArray_);
        glGenBuffers(1, &starBuffer_);
        glBindVertexArray(starArray_);
        glBindBuffer(GL_ARRAY_BUFFER, starBuffer_);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                     verts.data(), GL_STATIC_DRAW);
        constexpr GLsizei stride = kFloatsPerVertex * sizeof(float);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<void*>(5 * sizeof(float)));
        glBindVertexArray(0);
    }

    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_STREAM_DRAW);
    constexpr GLsizei stride = kFloatsPerVertex * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<void*>(5 * sizeof(float)));
    glBindVertexArray(0);
}

void SkyRenderer::shutdown() {
    if (starBuffer_) glDeleteBuffers(1, &starBuffer_);
    if (starArray_) glDeleteVertexArrays(1, &starArray_);
    if (vertexBuffer_) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_) glDeleteVertexArrays(1, &vertexArray_);
    if (whiteTexture_) glDeleteTextures(1, &whiteTexture_);
    starBuffer_ = starArray_ = vertexBuffer_ = vertexArray_ = 0;
    whiteTexture_ = 0; starCount_ = 0;
    program_.reset();
    textures_.reset();
}

void SkyRenderer::addQuad(std::vector<float>& out, const float pos[4][3],
                          const float uv[4][2], const float color[4]) {
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    for (const int i : order) {
        appendVertex(out, pos[i][0], pos[i][1], pos[i][2],
                     uv[i][0], uv[i][1], color);
    }
}

// Upload `vertices` once, then issue one draw per group.
static void drawGroups(ShaderProgram& program,
                       const std::vector<SkyRenderer::DrawGroup>& groups,
                       const std::vector<float>& vertices,
                       std::uint32_t vao, std::uint32_t vbo,
                       TextureManager* textures, std::uint32_t whiteTex) {
    (void)textures;
    if (vertices.empty()) return;
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_STREAM_DRAW);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    program.use();
    for (const auto& g : groups) {
        if (g.vertexCount == 0) continue;
        if (g.blend) {
            glEnable(GL_BLEND);
            if (g.additive) {
                // Java blendFuncSeparate(SRC_ALPHA, ONE, ONE, ZERO).
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ZERO);
            } else {
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            }
        } else {
            glDisable(GL_BLEND);
        }
        glDepthMask(g.depthWrite ? GL_TRUE : GL_FALSE);
        glDisable(GL_CULL_FACE);
        if (g.texture >= 0)
            glBindTexture(GL_TEXTURE_2D,
                          static_cast<GLuint>(g.texture));
        else
            glBindTexture(GL_TEXTURE_2D, whiteTex);
        program.setUniformMatrix4("mvp", g.mvp.data());
        program.setUniform4("tint", g.tint[0], g.tint[1], g.tint[2], g.tint[3]);
        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(g.firstVertex),
                     static_cast<GLsizei>(g.vertexCount));
    }
    // Restore the ambient GL contract the rest of the pipeline relies on:
    // every render pass ends with depth test AND cull face disabled — the
    // GUI/HUD batches never set them and would depth-fail/cull against the
    // world buffer otherwise.
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    ShaderProgram::stopUsing();
    glBindVertexArray(0);
}

void SkyRenderer::renderSky(const Camera::Matrix4& projection,
                            const Camera::Matrix4& camRotation,
                            const EnvironmentState& env,
                            double cameraY, float aspect, float fovDegrees) {
    (void)aspect; (void)fovDegrees;
    if (!program_ || !textures_) return;

    // Java renderSky: END draws only the end_sky box; Nether (SkyType.NONE)
    // draws nothing; overworld draws glow/sun/moon/stars/dark-sky.
    const Mat4 base = multiply(projection, camRotation);

    std::vector<float> vertices;
    std::vector<DrawGroup> groups;
    auto pushGroup = [&](Mat4 mvp, int tex, bool additive, bool depthWrite,
                         bool blend, const float tint[4] = nullptr) {
        DrawGroup g;
        g.firstVertex = static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex);
        g.mvp = mvp;
        g.texture = tex;
        g.additive = additive;
        g.depthWrite = depthWrite;
        g.blend = blend;
        if (tint) std::memcpy(g.tint, tint, sizeof(g.tint));
        groups.push_back(g);
        return groups.size() - 1;
    };
    auto texId = [&](const char* path) -> int {
        const auto* t = textures_->getTexture(path);
        return t ? static_cast<int>(t->getId()) : -1;
    };

    if (env.dimension == 2) {
        // Java renderEndSky: six textured quads forming a ±100 box,
        // tinted (40,40,40), normal alpha blend, depth writes off.
        const int tex = texId("minecraft/textures/environment/end_sky.png");
        const float gray[4] = {40.0f / 255.0f, 40.0f / 255.0f,
                               40.0f / 255.0f, 1.0f};
        static const Mat4 faceRot[6] = {
            Mat4{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1},
            rotateX(90.0f), rotateX(-90.0f),
            rotateX(180.0f), rotateZ(90.0f), rotateZ(-90.0f)};
        for (int i = 0; i < 6; ++i) {
            Mat4 mvp = multiply(base, faceRot[i]);
            const std::size_t groupIdx = groups.size();
            pushGroup(mvp, tex, false, false, true, gray);
            const float pos[4][3] = {
                {-100,-100,-100}, {-100,-100,100}, {100,-100,100}, {100,-100,-100}};
            const float uv[4][2] = {{0,0},{0,16},{16,16},{16,0}};
            addQuad(vertices, pos, uv, gray);
            groups[groupIdx].vertexCount =
                static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex) -
                groups[groupIdx].firstVertex;
        }
        drawGroups(*program_, groups, vertices, vertexArray_, vertexBuffer_,
                   textures_.get(), whiteTexture_);
        return;
    }
    if (env.dimension != 0) return; // Nether: SkyType.NONE

    const double skyA = skyAngle(env.timeOfDayTicks);
    const float rainFade = 1.0f - env.rainLevel;

    // --- Dawn/dusk horizon glow (SkyProperties.getSkyColor fan) ---
    float band[4];
    if (skyBandColor(skyA, band)) {
        // matrices: X(90) * Z(i2) * Z(90), i2 = 180 when sun below horizon.
        const float skyRad = static_cast<float>(skyA) * 2.0f * kPi;
        const float i2 = std::sin(skyRad) < 0.0f ? 180.0f : 0.0f;
        Mat4 chain = multiply(rotateX(90.0f), rotateZ(i2));
        chain = multiply(chain, rotateZ(90.0f));
        const Mat4 mvp = multiply(base, chain);
        const std::size_t gi = groups.size();
        pushGroup(mvp, -1, false, false, true);
        // TRIANGLE_FAN -> triangles: center (0,100,0) + ring of 16 segments.
        const float center[4] = {band[0], band[1], band[2], band[3]};
        const float edge[4] = {band[0], band[1], band[2], 0.0f};
        std::array<float, 3> ring[17];
        for (int n = 0; n <= 16; ++n) {
            const float o = static_cast<float>(n) * (kPi * 2.0f) / 16.0f;
            ring[n] = {std::sin(o) * 120.0f, std::cos(o) * 120.0f,
                       -std::cos(o) * 40.0f * band[3]};
        }
        for (int n = 0; n < 16; ++n) {
            appendVertex(vertices, 0, 100, 0, 0, 0, center);
            appendVertex(vertices, ring[n][0], ring[n][1], ring[n][2],
                         0, 0, edge);
            appendVertex(vertices, ring[n + 1][0], ring[n + 1][1],
                         ring[n + 1][2], 0, 0, edge);
        }
        groups[gi].vertexCount =
            static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex) -
            groups[gi].firstVertex;
    }

    // --- Sun + moon + stars (shared celestial rotation Y(-90)*X(angle*360)) ---
    Mat4 celestialMvp;
    {
        // matrices: Y(-90) * X(skyAngle*360) — Java keeps this on the stack
        // for sun, moon AND stars.
        Mat4 chain = multiply(rotateY(-90.0f),
                              rotateX(static_cast<float>(skyA) * 360.0f));
        celestialMvp = multiply(base, chain);
        const float sunColor[4] = {1, 1, 1, rainFade};
        const int sunTex = texId("minecraft/textures/environment/sun.png");
        const int moonTex = texId("minecraft/textures/environment/moon_phases.png");
        {
            const std::size_t gi = groups.size();
            pushGroup(celestialMvp, sunTex, true, false, true);
            const float pos[4][3] = {
                {-30,100,-30}, {30,100,-30}, {30,100,30}, {-30,100,30}};
            const float uv[4][2] = {{0,0},{1,0},{1,1},{0,1}};
            addQuad(vertices, pos, uv, sunColor);
            groups[gi].vertexCount =
                static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex) -
                groups[gi].firstVertex;
        }
        {
            // Moon phases texture: 4x2 grid; phase = moonPhase%4 /4 u,
            // (phase/4%2)/2 v.
            const int phase = moonPhase(env.totalTimeTicks);
            const int sx = phase % 4, mx = (phase / 4) % 2;
            const float t = static_cast<float>(sx) / 4.0f;
            const float o = static_cast<float>(mx) / 2.0f;
            const float p = static_cast<float>(sx + 1) / 4.0f;
            const float q = static_cast<float>(mx + 1) / 2.0f;
            const std::size_t gi = groups.size();
            pushGroup(celestialMvp, moonTex, true, false, true);
            const float pos[4][3] = {
                {-20,-100,20}, {20,-100,20}, {20,-100,-20}, {-20,-100,-20}};
            const float uv[4][2] = {{p,q},{t,q},{t,o},{p,o}};
            addQuad(vertices, pos, uv, sunColor);
            groups[gi].vertexCount =
                static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex) -
                groups[gi].firstVertex;
        }
    }

    // --- Stars (static VBO, additive, alpha = brightness * (1-rain)) ---
    {
        const float u = starBrightness(skyA) * rainFade;
        if (u > 0.0f && starCount_ > 0) {
            glBindVertexArray(starArray_);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ZERO);
            glDepthMask(GL_FALSE);
            glDisable(GL_CULL_FACE);
            glBindTexture(GL_TEXTURE_2D, whiteTexture_);
            program_->use();
            program_->setUniformMatrix4("mvp", celestialMvp.data());
            program_->setUniform4("tint", u, u, u, u);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(starCount_));
            ShaderProgram::stopUsing();
            glBindVertexArray(0);
            glDepthMask(GL_TRUE);
            glDisable(GL_CULL_FACE);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
        }
    }

    // --- Dark sky below the horizon (cameraY < skyDarknessHeight=63) ---
    if (cameraY < 63.0) {
        // renderSkyHalf(-16, bottom=true) grid + translate(0,12,0), black,
        // opaque (Java disables blending for this pass).
        const Mat4 chain = translate(0.0f, 12.0f, 0.0f);
        const Mat4 mvp = multiply(base, chain);
        const std::size_t gi = groups.size();
        pushGroup(mvp, -1, false, false, false);
        const float black[4] = {0, 0, 0, 1};
        for (int k = -384; k <= 384; k += 64) {
            for (int l = -384; l <= 384; l += 64) {
                // bottom=true swaps f/g.
                const float f = static_cast<float>(k + 64);
                const float g = static_cast<float>(k);
                const float pos[4][3] = {
                    {f, -16.0f, static_cast<float>(l)},
                    {g, -16.0f, static_cast<float>(l)},
                    {g, -16.0f, static_cast<float>(l + 64)},
                    {f, -16.0f, static_cast<float>(l + 64)}};
                const float uv[4][2] = {{0,0},{0,0},{0,0},{0,0}};
                addQuad(vertices, pos, uv, black);
            }
        }
        groups[gi].vertexCount =
            static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex) -
            groups[gi].firstVertex;
    }

    drawGroups(*program_, groups, vertices, vertexArray_, vertexBuffer_,
               textures_.get(), whiteTexture_);
}

void SkyRenderer::renderClouds(const Camera::Matrix4& projection,
                               const Camera::Matrix4& camRotation,
                               const EnvironmentState& env,
                               double cameraX, double cameraY, double cameraZ,
                               float aspect, float fovDegrees, bool fancyGraphics) {
    (void)aspect; (void)fovDegrees;
    if (!program_ || !textures_ || env.dimension != 0) return;
    const double cloudsHeight = 128.0; // Overworld SkyProperties.

    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - startTime_).count();
    const double ticks = elapsed * 20.0;
    const double e = (ticks) * 0.03;
    double i = (cameraX + e) / 12.0;
    const double j = cloudsHeight - cameraY + 0.33;
    double k = cameraZ / 12.0 + 0.33;
    i -= std::floor(i / 2048.0) * 2048.0;
    k -= std::floor(k / 2048.0) * 2048.0;
    const float l = static_cast<float>(i - std::floor(i));
    const float m = static_cast<float>(j / 4.0 - std::floor(j / 4.0)) * 4.0f;
    const float n = static_cast<float>(k - std::floor(k));

    const auto cc = cloudsColor(skyAngle(env.timeOfDayTicks), env.rainLevel,
                                env.thunderLevel);
    const float mu = cc[0], mv = cc[1], mw = cc[2];
    const float pk = 0.9f, pq = 0.9f, pr = 0.9f;   // side tint 0.9
    const float vk = 0.8f, vv = 0.8f, vw = 0.8f;   // z-side tint 0.8
    const float tk = mu * 0.7f, tv = mv * 0.7f, tw = mw * 0.7f; // bottom 0.7

    const Mat4 base = multiply(projection, camRotation);
    Mat4 chain = multiply(base, scale(12.0f, 1.0f, 12.0f));
    chain = multiply(chain, translate(-l, m, -n));

    std::vector<float> vertices;
    const auto* cloudTex = textures_->getTexture(
        "minecraft/textures/environment/clouds.png");
    const int cloudTexId = cloudTex ? static_cast<int>(cloudTex->getId()) : -1;

    const float kOffU = static_cast<float>(std::floor(i)) * 0.00390625f;
    const float kOffV = static_cast<float>(std::floor(k)) * 0.00390625f;
    const float ab = static_cast<float>(std::floor(j / 4.0)) * 4.0f;
    const float alpha = 0.8f;
    const float eps = 9.765625e-4f;

    std::vector<DrawGroup> groups;
    {
        DrawGroup g;
        g.firstVertex = 0;
        g.mvp = chain;
        g.texture = cloudTexId;
        g.additive = false;
        g.depthWrite = true;   // Java depthMask(true) for clouds
        g.blend = true;
        groups.push_back(g);
        if (fancyGraphics) {
            for (int ac = -3; ac <= 4; ++ac) {
                for (int ad = -3; ad <= 4; ++ad) {
                    const float ae = static_cast<float>(ac) * 8.0f;
                    const float af = static_cast<float>(ad) * 8.0f;
                    const auto face = [&](float x0, float y0, float z0,
                                          float x1, float y1, float z1,
                                          float r, float gc, float b,
                                          bool flip) {
                        // Java emits 4 verts per quad; -> 2 tris.
                        const float pos[4][3] = {
                            {x0,y0,z0},{x1,y0,z1},{x1,y1,z1},{x0,y1,z0}};
                        const float uv[4][2] = {
                            {x0 * 0.00390625f + kOffU, z0 * 0.00390625f + kOffV},
                            {x1 * 0.00390625f + kOffU, z0 * 0.00390625f + kOffV},
                            {x1 * 0.00390625f + kOffU, z1 * 0.00390625f + kOffV},
                            {x0 * 0.00390625f + kOffU, z1 * 0.00390625f + kOffV}};
                        // For side faces Java uses per-axis UVs; handled by
                        // callers passing already-computed uvs via quadUV.
                        (void)flip;
                        addQuad(vertices, pos, uv,
                                std::array<float,4>{r, gc, b, alpha}.data());
                    };
                    (void)face;
                    // Bottom (ab > -5), top (ab <= 5), sides.
                    if (ab > -5.0f) {
                        const float pos[4][3] = {
                            {ae, ab, af + 8}, {ae + 8, ab, af + 8},
                            {ae + 8, ab, af}, {ae, ab, af}};
                        const float uv[4][2] = {
                            {ae * 0.00390625f + kOffU, (af + 8) * 0.00390625f + kOffV},
                            {(ae + 8) * 0.00390625f + kOffU, (af + 8) * 0.00390625f + kOffV},
                            {(ae + 8) * 0.00390625f + kOffU, af * 0.00390625f + kOffV},
                            {ae * 0.00390625f + kOffU, af * 0.00390625f + kOffV}};
                        addQuad(vertices, pos, uv,
                                std::array<float,4>{tk, tv, tw, alpha}.data());
                    }
                    if (ab <= 5.0f) {
                        const float pos[4][3] = {
                            {ae, ab + 4.0f - eps, af + 8}, {ae + 8, ab + 4.0f - eps, af + 8},
                            {ae + 8, ab + 4.0f - eps, af}, {ae, ab + 4.0f - eps, af}};
                        const float uv[4][2] = {
                            {ae * 0.00390625f + kOffU, (af + 8) * 0.00390625f + kOffV},
                            {(ae + 8) * 0.00390625f + kOffU, (af + 8) * 0.00390625f + kOffV},
                            {(ae + 8) * 0.00390625f + kOffU, af * 0.00390625f + kOffV},
                            {ae * 0.00390625f + kOffU, af * 0.00390625f + kOffV}};
                        addQuad(vertices, pos, uv,
                                std::array<float,4>{mu, mv, mw, alpha}.data());
                    }
                    // Side strips: -X (ac>-1), +X (ac<=1), -Z (ad>-1), +Z (ad<=1).
                    if (ac > -1) {
                        for (int ag = 0; ag < 8; ++ag) {
                            const float x = ae + static_cast<float>(ag);
                            const float pos[4][3] = {
                                {x, ab, af + 8}, {x, ab + 4, af + 8},
                                {x, ab + 4, af}, {x, ab, af}};
                            const float u = (x + 0.5f) * 0.00390625f + kOffU;
                            const float uv[4][2] = {
                                {u, (af + 8) * 0.00390625f + kOffV},
                                {u, (af + 8) * 0.00390625f + kOffV},
                                {u, af * 0.00390625f + kOffV},
                                {u, af * 0.00390625f + kOffV}};
                            // Java UVs vary v by y? No — side UVs use x for u
                            // and z for v, same for top/bottom verts.
                            addQuad(vertices, pos, uv,
                                    std::array<float,4>{pk, pq, pr, alpha}.data());
                        }
                    }
                    if (ac <= 1) {
                        for (int ag = 0; ag < 8; ++ag) {
                            const float x = ae + static_cast<float>(ag) + 1.0f - eps;
                            const float pos[4][3] = {
                                {x, ab, af + 8}, {x, ab + 4, af + 8},
                                {x, ab + 4, af}, {x, ab, af}};
                            const float u = (x + 0.5f) * 0.00390625f + kOffU;
                            const float uv[4][2] = {
                                {u, (af + 8) * 0.00390625f + kOffV},
                                {u, (af + 8) * 0.00390625f + kOffV},
                                {u, af * 0.00390625f + kOffV},
                                {u, af * 0.00390625f + kOffV}};
                            addQuad(vertices, pos, uv,
                                    std::array<float,4>{pk, pq, pr, alpha}.data());
                        }
                    }
                    if (ad > -1) {
                        for (int ag = 0; ag < 8; ++ag) {
                            const float z = af + static_cast<float>(ag);
                            const float pos[4][3] = {
                                {ae, ab + 4, z}, {ae + 8, ab + 4, z},
                                {ae + 8, ab, z}, {ae, ab, z}};
                            const float v = (z + 0.5f) * 0.00390625f + kOffV;
                            const float uv[4][2] = {
                                {ae * 0.00390625f + kOffU, v},
                                {(ae + 8) * 0.00390625f + kOffU, v},
                                {(ae + 8) * 0.00390625f + kOffU, v},
                                {ae * 0.00390625f + kOffU, v}};
                            addQuad(vertices, pos, uv,
                                    std::array<float,4>{vk, vv, vw, alpha}.data());
                        }
                    }
                    if (ad <= 1) {
                        for (int ag = 0; ag < 8; ++ag) {
                            const float z = af + static_cast<float>(ag) + 1.0f - eps;
                            const float pos[4][3] = {
                                {ae, ab + 4, z}, {ae + 8, ab + 4, z},
                                {ae + 8, ab, z}, {ae, ab, z}};
                            const float v = (z + 0.5f) * 0.00390625f + kOffV;
                            const float uv[4][2] = {
                                {ae * 0.00390625f + kOffU, v},
                                {(ae + 8) * 0.00390625f + kOffU, v},
                                {(ae + 8) * 0.00390625f + kOffU, v},
                                {ae * 0.00390625f + kOffU, v}};
                            addQuad(vertices, pos, uv,
                                    std::array<float,4>{vk, vv, vw, alpha}.data());
                        }
                    }
                }
            }
        } else {
            // FAST: four big bottom quads at y=ab covering ±32 units.
            for (int ah = -32; ah < 32; ah += 32) {
                for (int ai = -32; ai < 32; ai += 32) {
                    const float pos[4][3] = {
                        {static_cast<float>(ah), ab, static_cast<float>(ai + 32)},
                        {static_cast<float>(ah + 32), ab, static_cast<float>(ai + 32)},
                        {static_cast<float>(ah + 32), ab, static_cast<float>(ai)},
                        {static_cast<float>(ah), ab, static_cast<float>(ai)}};
                    const float uv[4][2] = {
                        {static_cast<float>(ah) * 0.00390625f + kOffU,
                         static_cast<float>(ai + 32) * 0.00390625f + kOffV},
                        {static_cast<float>(ah + 32) * 0.00390625f + kOffU,
                         static_cast<float>(ai + 32) * 0.00390625f + kOffV},
                        {static_cast<float>(ah + 32) * 0.00390625f + kOffU,
                         static_cast<float>(ai) * 0.00390625f + kOffV},
                        {static_cast<float>(ah) * 0.00390625f + kOffU,
                         static_cast<float>(ai) * 0.00390625f + kOffV}};
                    addQuad(vertices, pos, uv,
                            std::array<float,4>{mu, mv, mw, alpha}.data());
                }
            }
        }
        groups[0].vertexCount =
            static_cast<std::uint32_t>(vertices.size() / kFloatsPerVertex);
    }

    drawGroups(*program_, groups, vertices, vertexArray_, vertexBuffer_,
               textures_.get(), whiteTexture_);
}

void SkyRenderer::renderWeather(
        const std::shared_ptr<const network::WorldSnapshot>& world,
        const Camera::Matrix4& viewProjection,
        const EnvironmentState& env,
        double cameraX, double cameraY, double cameraZ,
        bool fancyGraphics) {
    if (!program_ || !textures_ || !world || !world->isValid() ||
        env.dimension != 0) return;
    const float h = env.rainLevel;
    if (h <= 0.0f) return;

    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - startTime_).count();
    const double ticks = elapsed * 20.0;
    const float n = static_cast<float>(ticks); // Java this.ticks + tickDelta

    const int i = static_cast<int>(std::floor(cameraX));
    const int j = static_cast<int>(std::floor(cameraY));
    const int k = static_cast<int>(std::floor(cameraZ));
    const int l = fancyGraphics ? 10 : 5;

    const auto* rainTex = textures_->getTexture(
        "minecraft/textures/environment/rain.png");
    const auto* snowTex = textures_->getTexture(
        "minecraft/textures/environment/snow.png");
    const int rainTexId = rainTex ? static_cast<int>(rainTex->getId()) : -1;
    const int snowTexId = snowTex ? static_cast<int>(snowTex->getId()) : -1;

    std::vector<float> rainVerts, snowVerts;
    // Per-column top-height scan (MOTION_BLOCKING approximation:
    // solid-or-fluid blocks only, matching Java's heightmap semantics
    // closely enough for streak placement).
    auto topHeight = [&](int wx, int wz) -> int {
        const int lx = wx - world->originX;
        const int lz = wz - world->originZ;
        if (lx < 0 || lx >= world->width || lz < 0 || lz >= world->depth)
            return std::numeric_limits<int>::min();
        for (int y = world->minY + world->height - 1; y >= world->minY; --y) {
            const std::uint16_t id = world->getBlock(lx, y, lz);
            if (id == 0) continue;
            const auto& def = block::Blocks::get(static_cast<block::BlockId>(id));
            // Java Heightmap.Type.MOTION_BLOCKING — material.blocksMotion.
            if (!block::materialAllowsMovement(def.name)) return y;
        }
        return world->minY;
    };
    // Java Biome.Precipitation.NONE — desert and badlands (mesa) biomes
    // never precipitate.
    auto noPrecipitation = [&](int wx, int wz) -> bool {
        const int lx = wx - world->originX;
        const int lz = wz - world->originZ;
        if (lx < 0 || lx >= world->width || lz < 0 || lz >= world->depth ||
            world->biomes.size() !=
                static_cast<std::size_t>(world->width) * world->depth)
            return false;
        const std::uint8_t id = world->biomes[static_cast<std::size_t>(lz) *
                                               world->width + lx];
        const std::string& name =
            world::gen::BiomeRegistry::fromRawId(id).name;
        return name.find("desert") != std::string::npos ||
               name.find("badlands") != std::string::npos;
    };
    auto biomeTemp = [&](int wx, int wz, int wy) -> float {
        const int lx = wx - world->originX;
        const int lz = wz - world->originZ;
        if (lx < 0 || lx >= world->width || lz < 0 || lz >= world->depth ||
            world->biomes.size() !=
                static_cast<std::size_t>(world->width) * world->depth)
            return 1.0f;
        const std::uint8_t id = world->biomes[static_cast<std::size_t>(lz) *
                                               world->width + lx];
        return world::gen::BiomeRegistry::fromRawId(id).temperature;
    };

    for (int o = k - l; o <= k + l; ++o) {
        for (int p = i - l; p <= i + l; ++p) {
            const int q = (o - k + 16) * 32 + p - i + 16;
            const double r = weatherDirX_[q] * 0.5;
            const double s = weatherDirZ_[q] * 0.5;
            JavaRandom random(static_cast<std::int64_t>(
                p * p * 3121 + p * 45238971 ^ o * o * 418711 + o * 13761));
            if (noPrecipitation(p, o)) continue;
            const int t = topHeight(p, o);
            if (t == std::numeric_limits<int>::min()) continue;
            int u = j - l, v = j + l;
            if (u < t) u = t;
            if (v < t) v = t;
            if (u == v) continue;
            int w = t < j ? j : t;
            const float temp = biomeTemp(p, o, w);
            const bool isRain = temp >= 0.15f;
            std::vector<float>& verts = isRain ? rainVerts : snowVerts;
            const float aa = (static_cast<float>(p) + 0.5f) -
                             static_cast<float>(cameraX);
            const float ab = (static_cast<float>(o) + 0.5f) -
                             static_cast<float>(cameraZ);
            const float dist = std::sqrt(aa * aa + ab * ab) /
                               static_cast<float>(l);
            const float ad = ((1.0f - dist * dist) * 0.5f + 0.5f) * h;
            if (isRain) {
                const int y = (static_cast<int>(ticks) + p * p * 3121 +
                               p * 45238971 + o * o * 418711 + o * 13761) & 0x1F;
                const float zsc = -((static_cast<float>(y) +
                                     static_cast<float>(std::fmod(ticks, 1.0))) /
                                    32.0f) * (3.0f + random.nextFloat());
                const float uu = static_cast<float>(u) - static_cast<float>(cameraY);
                const float vv = static_cast<float>(v) - static_cast<float>(cameraY);
                const float x0 = static_cast<float>(p) - static_cast<float>(cameraX) -
                                 static_cast<float>(r) + 0.5f;
                const float x1 = static_cast<float>(p) - static_cast<float>(cameraX) +
                                 static_cast<float>(r) + 0.5f;
                const float z0 = static_cast<float>(o) - static_cast<float>(cameraZ) -
                                 static_cast<float>(s) + 0.5f;
                const float z1 = static_cast<float>(o) - static_cast<float>(cameraZ) +
                                 static_cast<float>(s) + 0.5f;
                const float white[4] = {1, 1, 1, ad};
                // Java QUADS [A,B,C,D] -> tris (A,B,C),(A,C,D).
                const float pos[4][3] = {
                    {x0, vv, z0}, {x1, vv, z1}, {x1, uu, z1}, {x0, uu, z0}};
                const float uv[4][2] = {
                    {0.0f, uu * 0.25f + zsc}, {1.0f, uu * 0.25f + zsc},
                    {1.0f, vv * 0.25f + zsc}, {0.0f, vv * 0.25f + zsc}};
                addQuad(verts, pos, uv, white);
            } else {
                const float af = -((static_cast<float>(
                                        static_cast<int>(ticks) & 0x1FF) +
                                    static_cast<float>(std::fmod(ticks, 1.0))) /
                                   512.0f);
                const float zjit = static_cast<float>(random.nextDouble() +
                    n * 0.01 * random.nextGaussian());
                const float ajit = static_cast<float>(random.nextDouble() +
                    n * random.nextGaussian() * 0.001);
                const float aj = ((1.0f - dist * dist) * 0.3f + 0.5f) * h;
                const float uu = static_cast<float>(u) - static_cast<float>(cameraY);
                const float vv = static_cast<float>(v) - static_cast<float>(cameraY);
                const float x0 = static_cast<float>(p) - static_cast<float>(cameraX) -
                                 static_cast<float>(r) + 0.5f;
                const float x1 = static_cast<float>(p) - static_cast<float>(cameraX) +
                                 static_cast<float>(r) + 0.5f;
                const float z0 = static_cast<float>(o) - static_cast<float>(cameraZ) -
                                 static_cast<float>(s) + 0.5f;
                const float z1 = static_cast<float>(o) - static_cast<float>(cameraZ) +
                                 static_cast<float>(s) + 0.5f;
                const float white[4] = {1, 1, 1, aj};
                const float pos[4][3] = {
                    {x0, vv, z0}, {x1, vv, z1}, {x1, uu, z1}, {x0, uu, z0}};
                const float uv[4][2] = {
                    {0.0f + zjit, uu * 0.25f + af + ajit},
                    {1.0f + zjit, uu * 0.25f + af + ajit},
                    {1.0f + zjit, vv * 0.25f + af + ajit},
                    {0.0f + zjit, vv * 0.25f + af + ajit}};
                addQuad(snowVerts, pos, uv, white);
            }
        }
    }

    // Two groups: rain then snow (Java flushes on mode switch; order within
    // a mode doesn't matter — alpha blend is order-independent enough for
    // streaks and Java itself only guarantees mode grouping).
    std::vector<DrawGroup> groups;
    std::vector<float> all;
    if (!rainVerts.empty()) {
        DrawGroup g;
        g.firstVertex = 0;
        g.vertexCount = static_cast<std::uint32_t>(rainVerts.size() / kFloatsPerVertex);
        g.mvp = viewProjection;
        g.texture = rainTexId;
        g.additive = false;
        g.depthWrite = false;
        g.blend = true;
        groups.push_back(g);
        all.insert(all.end(), rainVerts.begin(), rainVerts.end());
    }
    if (!snowVerts.empty()) {
        DrawGroup g;
        g.firstVertex = static_cast<std::uint32_t>(all.size() / kFloatsPerVertex);
        g.vertexCount = static_cast<std::uint32_t>(snowVerts.size() / kFloatsPerVertex);
        g.mvp = viewProjection;
        g.texture = snowTexId;
        g.additive = false;
        g.depthWrite = false;
        g.blend = true;
        groups.push_back(g);
        all.insert(all.end(), snowVerts.begin(), snowVerts.end());
    }
    if (groups.empty()) return;
    drawGroups(*program_, groups, all, vertexArray_, vertexBuffer_,
               textures_.get(), whiteTexture_);
}

} // namespace Render
