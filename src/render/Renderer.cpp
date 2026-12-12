#include "render/Renderer.h"
#include "inventory/ItemRegistry.h"
#include "render/ShaderProgram.h"
#include "render/Camera.h"
#include "render/BlockModelResolver.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Render {
namespace {

constexpr const char* GUI_VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec2 position;
layout (location = 1) in vec4 color;
layout (location = 2) in vec2 textureCoordinate;
uniform vec2 screenSize;
out vec4 vertexColor;
out vec2 uv;
void main() {
    vec2 clipPosition = (position / screenSize) * 2.0 - 1.0;
    gl_Position = vec4(clipPosition.x, -clipPosition.y, 0.0, 1.0);
    vertexColor = color;
    uv = textureCoordinate;
}
)glsl";

constexpr const char* GUI_FRAGMENT_SHADER = R"glsl(#version 330 core
in vec4 vertexColor;
in vec2 uv;
uniform sampler2D guiTexture;
uniform int useTexture;
out vec4 fragmentColor;
void main() {
    fragmentColor = vertexColor;
    if (useTexture != 0) fragmentColor *= texture(guiTexture, uv);
}
)glsl";

constexpr const char* PANORAMA_VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec2 position;
layout (location = 1) in vec3 viewDirection;
out vec3 direction;
void main() {
    direction = viewDirection;
    gl_Position = vec4(position, 0.0, 1.0);
}
)glsl";

constexpr const char* PANORAMA_FRAGMENT_SHADER = R"glsl(#version 330 core
in vec3 direction;
uniform samplerCube panorama;
out vec4 fragmentColor;
void main() {
    fragmentColor = texture(panorama, direction);
}
)glsl";

constexpr float PI = 3.14159265358979323846f;

std::array<float, 3> rotateX(const std::array<float, 3>& value, float angle) {
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    return {value[0], cosine * value[1] - sine * value[2], sine * value[1] + cosine * value[2]};
}

std::array<float, 3> rotateY(const std::array<float, 3>& value, float angle) {
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    return {cosine * value[0] + sine * value[2], value[1], -sine * value[0] + cosine * value[2]};
}

std::array<float, 3> rotateZ(const std::array<float, 3>& value, float angle) {
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    return {cosine * value[0] - sine * value[1], sine * value[0] + cosine * value[1], value[2]};
}

void appendVertex(std::vector<float>& vertices, float x, float y, float red, float green,
                  float blue, float alpha, float u, float v) {
    const float values[] = {x, y, red, green, blue, alpha, u, v};
    vertices.insert(vertices.end(), std::begin(values), std::end(values));
}

// Minecraft formatting colors (Java Formatting enum), RGB without alpha.
unsigned int sectionSignColor(char code, unsigned int baseColor) {
    static const unsigned int colors[] = {
        0x000000u, 0x0000AAu, 0x00AA00u, 0x00AAAAu,
        0xAA0000u, 0xAA00AAu, 0xFFAA00u, 0xAAAAAAu,
        0x555555u, 0x5555FFu, 0x55FF55u, 0x55FFFFu,
        0xFF5555u, 0xFF55FFu, 0xFFFF55u, 0xFFFFFFu,
    };
    int index = -1;
    if (code >= '0' && code <= '9') index = code - '0';
    else if (code >= 'a' && code <= 'f') index = code - 'a' + 10;
    if (index < 0) return baseColor;
    return (baseColor & 0xFF000000u) | colors[index];
}

// Returns the index just past a §-format sequence starting at i, or i if the
// bytes at i are not a format code. Handles both raw 0xA7 and UTF-8 C2 A7.
std::size_t skipFormattingCode(const std::string& text, std::size_t i) {
    const auto byte = [&](std::size_t pos) -> int {
        return pos < text.size() ? static_cast<unsigned char>(text[pos]) : -1;
    };
    int len = 0;
    if (byte(i) == 0xA7) len = 1;
    else if (byte(i) == 0xC2 && byte(i + 1) == 0xA7) len = 2;
    else return i;
    const int code = byte(i + len);
    if (code < 0) return i;
    const char c = static_cast<char>(code);
    const bool known = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                       c == 'k' || c == 'l' || c == 'm' || c == 'n' ||
                       c == 'o' || c == 'r';
    return known ? i + len + 1 : i;
}

// ---- Block-model item icons (Java baked item models) -------------------
// Same UV axis table as BlockRenderer's chunk mesher: uAxis/vAxis are
// 0=x,1=y,2=z and the sign flips the texture direction per face.
struct ItemFaceUvAxes { int uAxis, vAxis; float uSign, vSign; };
constexpr ItemFaceUvAxes kItemFaceUvAxes[6] = {
    {0, 2,  1.0f,  1.0f},  // up
    {0, 2,  1.0f, -1.0f},  // down
    {2, 1,  1.0f,  1.0f},  // west
    {2, 1, -1.0f,  1.0f},  // east
    {0, 1, -1.0f,  1.0f},  // north
    {0, 1,  1.0f,  1.0f},  // south
};

float itemAxisParam(float value, float lo, float hi, float sign) {
    if (hi - lo < 1e-6f) return 0.0f;
    const float t = (value - lo) / (hi - lo);
    return sign < 0.0f ? 1.0f - t : t;
}

// Corner order mirrors BlockRenderer's elementFaceCorners so face UVs map
// identically to the world renderer.
std::array<std::array<float, 3>, 4> itemElementFaceCorners(
    float x0, float y0, float z0, float x1, float y1, float z1, int dir) {
    switch (dir) {
    case 0: return {{{x0,y1,z0}, {x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}}};
    case 1: return {{{x0,y0,z1}, {x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}}};
    case 2: return {{{x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}}};
    case 3: return {{{x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}}};
    case 4: return {{{x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}}};
    default:return {{{x0,y0,z1}, {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}}};
    }
}

} // namespace

Renderer::Renderer() = default;
Renderer::~Renderer() { shutdown(); }

void Renderer::initialize(const std::filesystem::path& assetRoot) {
    assetRoot_ = assetRoot;
    textureManager_ = std::make_unique<TextureManager>(assetRoot_);
    fontProvider_ = FontProvider::load(assetRoot_);
    playerPreviewRenderer_ = std::make_unique<PlayerEntityRenderer>();
    playerPreviewRenderer_->initialize(assetRoot_);
    panoramaStart_ = std::chrono::steady_clock::now();
    glClearColor(0.025f, 0.035f, 0.055f, 1.0f);
    guiProgram_ = std::make_unique<ShaderProgram>(GUI_VERTEX_SHADER, GUI_FRAGMENT_SHADER);
    panoramaProgram_ = std::make_unique<ShaderProgram>(PANORAMA_VERTEX_SHADER, PANORAMA_FRAGMENT_SHADER);

    glGenVertexArrays(1, &guiVertexArray_);
    glGenBuffers(1, &guiVertexBuffer_);
    glBindVertexArray(guiVertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, guiVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    constexpr GLsizei stride = static_cast<GLsizei>(8 * sizeof(float));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(6 * sizeof(float)));
    glBindVertexArray(0);

    glGenVertexArrays(1, &panoramaVertexArray_);
    glGenBuffers(1, &panoramaVertexBuffer_);
    glBindVertexArray(panoramaVertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, panoramaVertexBuffer_);
    constexpr GLsizei panoramaStride = static_cast<GLsizei>(5 * sizeof(float));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, panoramaStride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, panoramaStride,
                          reinterpret_cast<const void*>(2 * sizeof(float)));
    glBindVertexArray(0);
    loadPanorama();
    loadTexture("minecraft/textures/gui/widgets.png");
    loadTexture("minecraft/textures/gui/title/minecraft.png");
    loadTexture("minecraft/textures/gui/title/edition.png");
    loadTexture("minecraft/textures/gui/title/mojang.png");
    loadTexture("minecraft/textures/gui/title/background/panorama_overlay.png");
    loadTexture("minecraft/textures/font/ascii.png");
}

void Renderer::shutdown() {
    if (guiVertexBuffer_ != 0) glDeleteBuffers(1, &guiVertexBuffer_);
    if (guiVertexArray_ != 0) glDeleteVertexArrays(1, &guiVertexArray_);
    if (panoramaVertexArray_ != 0) glDeleteVertexArrays(1, &panoramaVertexArray_);
    if (panoramaVertexBuffer_ != 0) glDeleteBuffers(1, &panoramaVertexBuffer_);
    textureManager_.reset();
    if (playerPreviewRenderer_) playerPreviewRenderer_->shutdown();
    playerPreviewRenderer_.reset();
    guiVertexBuffer_ = 0;
    guiVertexArray_ = 0;
    panoramaVertexArray_ = 0;
    panoramaVertexBuffer_ = 0;
    panoramaLoaded_ = false;
    guiProgram_.reset();
    panoramaProgram_.reset();
}

void Renderer::clear() { glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }

void Renderer::beginGui(int width, int height) {
    guiWidth_ = width;
    guiHeight_ = height;
    guiVertices_.clear();
    batchTexture_ = -1;
    glViewport(0, 0, width, height);
}

Client::Gui::DrawContext Renderer::createDrawContext() {
    Client::Gui::DrawContext context;
    context.fill = [this](int x, int y, int width, int height, unsigned int color) {
        if (batchTexture_ != 0) {
            flushGui();
            batchTexture_ = 0;
        }
        addRectangle(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                     static_cast<float>(height), color);
    };
    context.text = [this](const std::string& text, int x, int y, unsigned int color, bool centered, int scale) {
        addText(text, x, y, color, centered, scale);
    };
    context.rotatedText = [this](const std::string& text, float pivotX, float pivotY,
                                 float angleDegrees, float scale, unsigned int color) {
        addRotatedText(text, pivotX, pivotY, angleDegrees, scale, color);
    };
    context.clippedText = [this](const std::string& text, int x, int y, unsigned int color, int scale,
                                 int clipX, int clipY, int clipWidth, int clipHeight) {
        if (clipWidth <= 0 || clipHeight <= 0) return;
        flushGui();
        glEnable(GL_SCISSOR_TEST);
        glScissor(clipX, guiHeight_ - clipY - clipHeight, clipWidth, clipHeight);
        addText(text, x, y, color, false, scale);
        flushGui();
        glDisable(GL_SCISSOR_TEST);
    };
    context.textWidth = [this](const std::string& text, int scale) {
        scale = std::max(scale, 1);
        int width = 0;
        for (std::size_t i = 0; i < text.size();) {
            const std::size_t next = skipFormattingCode(text, i);
            if (next != i) {
                i = next;
                continue;
            }
            uint32_t codepoint = 0;
            decodeUtf8(text, i, codepoint);
            const FontGlyph* glyph = fontProvider_.find(codepoint);
            if (glyph) width += static_cast<int>(glyph->advance + 0.5f) * scale;
        }
        return width;
    };
    context.image = [this](const std::string& asset, int x, int y, int width, int height,
                           int u, int v, int sourceWidth, int sourceHeight,
                           int textureWidth, int textureHeight, unsigned int tint) {
        addImage(asset, x, y, width, height, u, v, sourceWidth, sourceHeight,
                 textureWidth, textureHeight, tint);
    };
    context.glint = [this](int x, int y, int width, int height) {
        drawGlint(x, y, width, height);
    };
    context.blockItem = [this](const std::string& topTexture, const std::string& xSideTexture,
                               const std::string& zSideTexture, int x, int y, int size) {
        addBlockItem(topTexture, xSideTexture, zSideTexture, x, y, size);
    };
    context.blockModel = [this](const std::string& blockName, int x, int y, int size) {
        addBlockModelItem(blockName, x, y, size);
    };
    context.builtinItem = [this](int itemId, int x, int y, int size) {
        addBuiltinItemModel(itemId, x, y, size);
    };
    context.playerModel = [this](int x, int y, int w, int h, float yawDegrees) {
        if (!playerPreviewRenderer_ || w <= 0 || h <= 0 || guiHeight_ <= 0) return;
        flushGui();
        // GUI coords are top-left origin; GL viewport is bottom-left.
        GLint previousViewport[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_VIEWPORT, previousViewport);
        const int glY = guiHeight_ - y - h;
        glViewport(x, glY, w, h);
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, glY, w, h);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        const Camera::Matrix4 viewProjection = Camera::makeViewProjection(
            static_cast<float>(w) / static_cast<float>(h),
            0.0, 1.15, -3.4, 0.0f, 8.0f, 40.0f);
        playerPreviewRenderer_->render(viewProjection, 0.0, 0.0, 0.0,
                                       yawDegrees, 0.0, 1.15, -3.4,
                                       0.0f, 0.0f, false);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glViewport(previousViewport[0], previousViewport[1],
                   previousViewport[2], previousViewport[3]);
    };
    context.clip = [this](int x, int y, int width, int height) {
        flushGui();
        if (guiHeight_ <= 0) return;
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, guiHeight_ - y - height, width, height);
    };
    context.resetClip = [this] {
        flushGui();
        glDisable(GL_SCISSOR_TEST);
    };
    context.panorama = [this] { renderPanorama(); };
    context.crosshair = [this](int cx, int cy) { drawCrosshair(cx, cy); };
    return context;
}

void Renderer::drawCrosshair(int cx, int cy) {
    // Java InGameHud.renderCrosshair: the plus sprite is icons.png region
    // (0,0,15,15) drawn 15 GUI px at screen center, blended with
    // ONE_MINUS_DST_COLOR/ONE_MINUS_SRC_COLOR so it inverts against the
    // world behind it (dark on bright sky, light on dark ground).
    flushGui();
    constexpr int kSpan = 45;  // 15 GUI px * 3x HUD scale
    addImage("minecraft/textures/gui/icons.png",
             cx - kSpan / 2, cy - kSpan / 2, kSpan, kSpan,
             0, 0, 15, 15, 256, 256, 0xffffffffu);
    flushGuiImpl(GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_SRC_COLOR,
                 GL_ONE, GL_ZERO);
}

void Renderer::flushGui() {
    flushGuiImpl(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                 GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::flushGuiImpl(unsigned int srcRGB, unsigned int dstRGB,
                            unsigned int srcA, unsigned int dstA) {
    if (guiVertices_.empty() || !guiProgram_ || guiWidth_ <= 0 || guiHeight_ <= 0) return;
    guiProgram_->use();
    guiProgram_->setUniform2("screenSize", static_cast<float>(guiWidth_), static_cast<float>(guiHeight_));
    const bool textured = batchTexture_ > 0;
    guiProgram_->setUniform("useTexture", textured ? 1 : 0);
    if (textured) {
        glActiveTexture(GL_TEXTURE0);
        textureManager_->bindTexture(batchTextureKey_);
        guiProgram_->setUniform("guiTexture", 0);
    }
    glEnable(GL_BLEND);
    glBlendFuncSeparate(srcRGB, dstRGB, srcA, dstA);
    glBindVertexArray(guiVertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, guiVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(guiVertices_.size() * sizeof(float)),
                 guiVertices_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(guiVertices_.size() / 8));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    ShaderProgram::stopUsing();
    guiVertices_.clear();
    batchTexture_ = -1;
}

void Renderer::addRectangle(float x, float y, float width, float height, unsigned int color) {
    if (width <= 0.0f || height <= 0.0f) return;
    const float red = static_cast<float>((color >> 16) & 0xff) / 255.0f;
    const float green = static_cast<float>((color >> 8) & 0xff) / 255.0f;
    const float blue = static_cast<float>(color & 0xff) / 255.0f;
    const float alpha = static_cast<float>((color >> 24) & 0xff) / 255.0f;
    const float right = x + width;
    const float bottom = y + height;
    appendVertex(guiVertices_, x, y, red, green, blue, alpha, 0.0f, 0.0f);
    appendVertex(guiVertices_, right, y, red, green, blue, alpha, 0.0f, 0.0f);
    appendVertex(guiVertices_, right, bottom, red, green, blue, alpha, 0.0f, 0.0f);
    appendVertex(guiVertices_, x, y, red, green, blue, alpha, 0.0f, 0.0f);
    appendVertex(guiVertices_, right, bottom, red, green, blue, alpha, 0.0f, 0.0f);
    appendVertex(guiVertices_, x, bottom, red, green, blue, alpha, 0.0f, 0.0f);
}

void Renderer::addImage(const std::string& asset, int x, int y, int width, int height,
                        int u, int v, int sourceWidth, int sourceHeight,
                        int textureWidth, int textureHeight, unsigned int tint) {
    const unsigned int texture = loadTexture(asset);
    if (batchTexture_ != static_cast<int>(texture)) {
        flushGui();
        batchTexture_ = static_cast<int>(texture);
        batchTextureKey_ = asset;
    }
    if (width <= 0 || height <= 0 || sourceWidth <= 0 || sourceHeight <= 0) return;
    const float red = static_cast<float>((tint >> 16) & 0xff) / 255.0f;
    const float green = static_cast<float>((tint >> 8) & 0xff) / 255.0f;
    const float blue = static_cast<float>(tint & 0xff) / 255.0f;
    const float alpha = static_cast<float>((tint >> 24) & 0xff) / 255.0f;
    const float left = static_cast<float>(u) / textureWidth;
    const float right = static_cast<float>(u + sourceWidth) / textureWidth;
    const float top = 1.0f - static_cast<float>(v) / textureHeight;
    const float bottom = 1.0f - static_cast<float>(v + sourceHeight) / textureHeight;
    const float x1 = static_cast<float>(x);
    const float y1 = static_cast<float>(y);
    const float x2 = x1 + width;
    const float y2 = y1 + height;
    appendVertex(guiVertices_, x1, y1, red, green, blue, alpha, left, top);
    appendVertex(guiVertices_, x2, y1, red, green, blue, alpha, right, top);
    appendVertex(guiVertices_, x2, y2, red, green, blue, alpha, right, bottom);
    appendVertex(guiVertices_, x1, y1, red, green, blue, alpha, left, top);
    appendVertex(guiVertices_, x2, y2, red, green, blue, alpha, right, bottom);
    appendVertex(guiVertices_, x1, y2, red, green, blue, alpha, left, bottom);
}

void Renderer::drawGlint(int x, int y, int width, int height) {
    // Port of Java ItemRenderer.renderGlint(textureManager, renderer, 8):
    // the item quad is re-rendered twice with enchanted_item_glint.png
    // under a texture matrix Scale(8) * Translate(scroll) * Rotate(angle)
    // and blendFunc(SRC_COLOR, ONE). t = 8 * (R * itemUV + (scroll, 0));
    // each unit tile of t-space is one full 64px texture repeat, appearing
    // on screen as a rotated square. We emit one quad per tile.
    if (width <= 0 || height <= 0 || guiHeight_ <= 0) return;
    const unsigned int texture =
        loadTexture("minecraft/textures/misc/enchanted_item_glint.png");
    if (batchTexture_ != static_cast<int>(texture)) {
        flushGui();
        batchTexture_ = static_cast<int>(texture);
        batchTextureKey_ = "minecraft/textures/misc/enchanted_item_glint.png";
    }

    const double nowMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    // Java tint -8372020 = 0xFF8040C4 (purple).
    const float tr = 0x80 / 255.0f, tg = 0x40 / 255.0f, tb = 0xC4 / 255.0f;
    constexpr double kScale = 8.0;

    for (int pass = 0; pass < 2; ++pass) {
        const double period = pass == 0 ? 3000.0 : 4873.0;
        const double phase = std::fmod(nowMs, period) / period / kScale;
        const double scroll = pass == 0 ? phase : -phase;
        const double angle = (pass == 0 ? -50.0 : 10.0) * M_PI / 180.0;
        const double c = std::cos(angle), s = std::sin(angle);
        // t = kScale * (R * p + (scroll, 0)); invert: p = R^-1 * (t/kScale - (scroll,0))
        // R^-1 = [[c, s], [-s, c]]
        auto toScreen = [&](double tx, double ty, float& sx, float& sy,
                            float& u, float& v) {
            const double px = c * (tx / kScale - scroll) + s * (ty / kScale);
            const double py = -s * (tx / kScale - scroll) + c * (ty / kScale);
            sx = static_cast<float>(x + px * width);
            sy = static_cast<float>(y + py * height);
            u = static_cast<float>(tx - std::floor(tx));
            v = static_cast<float>(1.0 - (ty - std::floor(ty)));
        };
        // t-range over p in [0,1]^2: t = kScale*(R*p + (scroll,0)).
        double minU = 1e30, maxU = -1e30, minV = 1e30, maxV = -1e30;
        for (int cx = 0; cx <= 1; ++cx) {
            for (int cy = 0; cy <= 1; ++cy) {
                const double rx = c * cx - s * cy + scroll;
                const double ry = s * cx + c * cy;
                minU = std::min(minU, kScale * rx); maxU = std::max(maxU, kScale * rx);
                minV = std::min(minV, kScale * ry); maxV = std::max(maxV, kScale * ry);
            }
        }
        const int i0 = static_cast<int>(std::floor(minU));
        const int i1 = static_cast<int>(std::ceil(maxU));
        const int j0 = static_cast<int>(std::floor(minV));
        const int j1 = static_cast<int>(std::ceil(maxV));
        for (int j = j0; j < j1; ++j) {
            for (int i = i0; i < i1; ++i) {
                // Tile corners in t-space; skip tiles fully outside the rect.
                float sx[4], sy[4], su[4], sv[4];
                float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
                const double tc[4][2] = {
                    {static_cast<double>(i), static_cast<double>(j)},
                    {static_cast<double>(i) + 1.0, static_cast<double>(j)},
                    {static_cast<double>(i) + 1.0, static_cast<double>(j) + 1.0},
                    {static_cast<double>(i), static_cast<double>(j) + 1.0}};
                for (int k = 0; k < 4; ++k) {
                    toScreen(tc[k][0], tc[k][1], sx[k], sy[k], su[k], sv[k]);
                    bx0 = std::min(bx0, sx[k]); by0 = std::min(by0, sy[k]);
                    bx1 = std::max(bx1, sx[k]); by1 = std::max(by1, sy[k]);
                }
                if (bx1 < x || bx0 > x + width || by1 < y || by0 > y + height)
                    continue;
                const int order[6] = {0, 1, 2, 0, 2, 3};
                for (int k = 0; k < 6; ++k) {
                    const int idx = order[k];
                    appendVertex(guiVertices_, sx[idx], sy[idx],
                                 tr, tg, tb, 1.0f, su[idx], sv[idx]);
                }
            }
        }
    }
    flushGuiImpl(GL_SRC_COLOR, GL_ONE, GL_SRC_COLOR, GL_ONE);
}

void Renderer::addBlockItem(const std::string& topTexture, const std::string& xSideTexture,
                            const std::string& zSideTexture, int x, int y, int size) {
    if (size <= 0) return;

    struct Point3 { float x; float y; float z; };
    struct Point2 { float x; float y; };
    constexpr float invCameraLength = 1.0f / 7.0710678f;
    constexpr float invHorizontalLength = 1.0f / 6.4031242f;
    const Point3 camera = {4.0f * invCameraLength, 3.0f * invCameraLength, 5.0f * invCameraLength};
    const Point3 right = {5.0f * invHorizontalLength, 0.0f, -4.0f * invHorizontalLength};
    const Point3 up = {
        camera.y * right.z - camera.z * right.y,
        camera.z * right.x - camera.x * right.z,
        camera.x * right.y - camera.y * right.x
    };
    const float scale = static_cast<float>(size) * 0.72f;
    const float centerX = static_cast<float>(x) + static_cast<float>(size) * 0.5f;
    const float centerY = static_cast<float>(y) + static_cast<float>(size) * 0.57f;
    const auto project = [&](Point3 point) {
        const float localX = point.x - 0.5f;
        const float localY = point.y - 0.5f;
        const float localZ = point.z - 0.5f;
        return Point2{
            centerX + (right.x * localX + right.y * localY + right.z * localZ) * scale,
            centerY - (up.x * localX + up.y * localY + up.z * localZ) * scale
        };
    };
    const auto drawQuad = [&](const std::string& texture, const std::array<Point3, 4>& points,
                              unsigned int tint) {
        const unsigned int textureId = loadTexture(texture);
        if (batchTexture_ != static_cast<int>(textureId)) {
            flushGui();
            batchTexture_ = static_cast<int>(textureId);
            batchTextureKey_ = texture;
        }
        const float red = static_cast<float>((tint >> 16) & 0xff) / 255.0f;
        const float green = static_cast<float>((tint >> 8) & 0xff) / 255.0f;
        const float blue = static_cast<float>(tint & 0xff) / 255.0f;
        constexpr std::array<std::array<float, 2>, 4> uv = {{{0.0f, 1.0f}, {1.0f, 1.0f},
                                                              {1.0f, 0.0f}, {0.0f, 0.0f}}};
        std::array<Point2, 4> projected{};
        for (std::size_t index = 0; index < points.size(); ++index) projected[index] = project(points[index]);
        const auto append = [&](int index) {
            appendVertex(guiVertices_, projected[index].x, projected[index].y,
                         red, green, blue, 1.0f, uv[index][0], uv[index][1]);
        };
        append(0); append(1); append(2);
        append(0); append(2); append(3);
    };

    // Draw the two vertical faces first, followed by the top face.
    drawQuad(xSideTexture, {{{1,0,0}, {1,0,1}, {1,1,1}, {1,1,0}}}, 0xffb0b0b0u);
    drawQuad(zSideTexture, {{{0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}}}, 0xffd0d0d0u);
    drawQuad(topTexture, {{{0,1,0}, {1,1,0}, {1,1,1}, {0,1,1}}}, 0xffffffffu);
}

void Renderer::addBlockModelItem(const std::string& blockName, int x, int y, int size) {
    const render::BlockModelTextures& model =
        render::BlockModelResolver::forBlock(blockName);
    if (!model.resolved || model.elements.empty()) {
        if (model.resolved)
            addBlockItem(model.faces[0], model.faces[3], model.faces[4],
                         x, y, size);
        return;
    }
    if (size <= 0) return;

    struct Point3 { float x; float y; float z; };
    struct Point2 { float x; float y; };
    constexpr float invCameraLength = 1.0f / 7.0710678f;
    constexpr float invHorizontalLength = 1.0f / 6.4031242f;
    const Point3 camera = {4.0f * invCameraLength, 3.0f * invCameraLength, 5.0f * invCameraLength};
    const Point3 right = {5.0f * invHorizontalLength, 0.0f, -4.0f * invHorizontalLength};
    const Point3 up = {
        camera.y * right.z - camera.z * right.y,
        camera.z * right.x - camera.x * right.z,
        camera.x * right.y - camera.y * right.x
    };
    const float scale = static_cast<float>(size) * 0.72f;
    const float centerX = static_cast<float>(x) + static_cast<float>(size) * 0.5f;
    const float centerY = static_cast<float>(y) + static_cast<float>(size) * 0.57f;
    const auto project = [&](Point3 point) {
        const float localX = point.x - 0.5f;
        const float localY = point.y - 0.5f;
        const float localZ = point.z - 0.5f;
        return Point2{
            centerX + (right.x * localX + right.y * localY + right.z * localZ) * scale,
            centerY - (up.x * localX + up.y * localY + up.z * localZ) * scale
        };
    };

    // Collect every camera-facing element face (up +y, east +x, south +z —
    // the same three quads addBlockItem draws), then emit far-to-near so
    // overlapping elements (stairs, frames) layer correctly.
    struct ItemQuad {
        float depth;
        std::string texture;
        std::array<Point3, 4> points;
        std::array<std::array<float, 2>, 4> uvs;
    };
    std::vector<ItemQuad> quads;
    // dir order for sorting stability: far side (+z? camera sits at +x+y+z,
    // so smaller x+y+z is farther) — depth key sorts ascending below.
    for (const render::BlockModelElement& element : model.elements) {
        if (element.rotAxis >= 0) continue; // unsupported rotation
        const float lo[3] = {element.x0, element.y0, element.z0};
        const float hi[3] = {element.x1, element.y1, element.z1};
        for (const int dir : {0, 3, 5}) {
            const auto& face = element.faces[dir];
            if (!face || face->texture.empty()) continue;
            const auto corners = itemElementFaceCorners(
                element.x0, element.y0, element.z0,
                element.x1, element.y1, element.z1, dir);
            const ItemFaceUvAxes& axes = kItemFaceUvAxes[dir];
            ItemQuad quad;
            quad.texture = face->texture;
            quad.depth = 0.0f;
            for (int c = 0; c < 4; ++c) {
                const float pv[3] = {corners[c][0], corners[c][1], corners[c][2]};
                const float tU = itemAxisParam(pv[axes.uAxis],
                                               lo[axes.uAxis], hi[axes.uAxis],
                                               axes.uSign);
                const float tV = itemAxisParam(pv[axes.vAxis],
                                               lo[axes.vAxis], hi[axes.vAxis],
                                               axes.vSign);
                quad.uvs[c] = {face->u0 + tU * (face->u1 - face->u0),
                               face->v0 + tV * (face->v1 - face->v0)};
                quad.points[c] = {pv[0], pv[1], pv[2]};
                quad.depth += pv[0] + pv[1] + pv[2];
            }
            quads.push_back(std::move(quad));
        }
    }
    std::stable_sort(quads.begin(), quads.end(),
                     [](const ItemQuad& a, const ItemQuad& b) {
                         return a.depth < b.depth;
                     });

    for (const ItemQuad& quad : quads) {
        const unsigned int textureId = loadTexture(quad.texture);
        if (batchTexture_ != static_cast<int>(textureId)) {
            flushGui();
            batchTexture_ = static_cast<int>(textureId);
            batchTextureKey_ = quad.texture;
        }
        std::array<Point2, 4> projected{};
        for (std::size_t i = 0; i < 4; ++i) projected[i] = project(quad.points[i]);
        const auto append = [&](int index) {
            appendVertex(guiVertices_, projected[index].x, projected[index].y,
                         1.0f, 1.0f, 1.0f, 1.0f,
                         quad.uvs[index][0], quad.uvs[index][1]);
        };
        append(0); append(1); append(2);
        append(0); append(2); append(3);
    }
}

// ---- Builtin/entity item icons (Java BuiltinModelItemRenderer) ---------
// The shield and other builtin/entity items have no baked sprite; Java
// renders an entity model cuboid set even in GUIs. The GUI batch has no
// depth buffer, so every face is emitted and sorted far-to-near like
// addBlockModelItem.

struct GuiItemQuad {
    float depth;
    std::string texture;
    std::array<std::array<float, 3>, 4> points;
    std::array<std::array<float, 2>, 4> uvs;
};

// Port of PlayerEntityRenderer's appendTridentBox face table: Java Box
// polygon order/UV rects (ModelPart.addCuboid) in model pixels. The
// corner() mapping (x/16, -y/16, -z/16) bakes in the
// BuiltinModelItemRenderer scale(1,-1,-1); UVs use the same
// (u/texSize, 1-v/texSize) convention the GUI batch samples with.
void appendGuiShieldBox(std::vector<GuiItemQuad>& quads,
                        const std::string& texture,
                        float x0, float y0, float z0,
                        float x1, float y1, float z1,
                        float tu, float tv, float w, float h, float d) {
    constexpr float texSize = 64.0f;  // shield_base_nopattern.png
    const auto corner = [](float x, float y, float z) {
        return std::array<float, 3>{x / 16.0f, -y / 16.0f, -z / 16.0f};
    };
    const auto a = corner(x0, y0, z0), b = corner(x1, y0, z0);
    const auto c = corner(x1, y1, z0), dd = corner(x0, y1, z0);
    const auto e = corner(x0, y0, z1), f = corner(x1, y0, z1);
    const auto g = corner(x1, y1, z1), hh = corner(x0, y1, z1);
    const float u = tu, v = tv;
    // (positions, u0, u1, v0, v1) — identical face table to
    // PlayerEntityRenderer's appendTridentBox.
    const std::array<std::pair<std::array<std::array<float, 3>, 4>,
                               std::array<float, 4>>, 6> faces = {{
        {std::array<std::array<float, 3>, 4>{f, b, c, g},
         {u + d + w, u + d + w + d, v + d, v + d + h}},
        {std::array<std::array<float, 3>, 4>{a, e, hh, dd},
         {u, u + d, v + d, v + d + h}},
        {std::array<std::array<float, 3>, 4>{f, e, a, b},
         {u + d, u + d + w, v, v + d}},
        {std::array<std::array<float, 3>, 4>{c, dd, hh, g},
         {u + d + w, u + d + 2.0f * w, v + d, v}},
        {std::array<std::array<float, 3>, 4>{b, a, dd, c},
         {u + d, u + d + w, v + d, v + d + h}},
        {std::array<std::array<float, 3>, 4>{e, f, g, hh},
         {u + d + w + d, u + d + w + d + w, v + d, v + d + h}},
    }};
    for (const auto& face : faces) {
        const auto& points = face.first;
        const auto& uvRect = face.second;
        GuiItemQuad quad;
        quad.texture = texture;
        quad.points = points;
        quad.depth = 0.0f;
        const float us[4] = {uvRect[1], uvRect[0], uvRect[0], uvRect[1]};
        const float vs[4] = {uvRect[2], uvRect[2], uvRect[3], uvRect[3]};
        for (int i = 0; i < 4; ++i)
            quad.uvs[i] = {us[i] / texSize, 1.0f - vs[i] / texSize};
        quads.push_back(std::move(quad));
    }
}

void Renderer::addBuiltinItemModel(int itemId, int x, int y, int size) {
    if (size <= 0) return;
    const inventory::ItemDefinition* def =
        inventory::ItemRegistry::byId(itemId);
    if (!def) return;

    constexpr const char* kShieldTexture =
        "minecraft/textures/entity/shield_base_nopattern.png";
    std::vector<GuiItemQuad> quads;
    // Java ShieldEntityModel (64x64 texture): 12x22x1 board plus the
    // 2x6x6 handle boss, matching PlayerEntityRenderer's held-item port.
    if (def->identifier == "minecraft:shield") {
        appendGuiShieldBox(quads, kShieldTexture,
                           -6.0f, -11.0f, -2.0f, 6.0f, 11.0f, -1.0f,
                           0.0f, 0.0f, 12.0f, 22.0f, 1.0f);
        appendGuiShieldBox(quads, kShieldTexture,
                           -1.0f, -3.0f, -1.0f, 1.0f, 3.0f, 5.0f,
                           26.0f, 0.0f, 2.0f, 6.0f, 6.0f);
    } else {
        return;
    }

    // shield.json "gui" display transform: rotation [15,-25,-5],
    // translation [2,3,0] (1/16 units), scale 0.65 — same composition as
    // the held-item path (scale, then Rz/Ry/Rx, then translate).
    const float deg = PI / 180.0f;
    const float rx = 15.0f * deg, ry = -25.0f * deg, rz = -5.0f * deg;
    const std::array<float, 3> translate{2.0f / 16.0f, 3.0f / 16.0f, 0.0f};
    const float scale = 0.65f;
    auto transformPoint = [&](std::array<float, 3> p) {
        p = {p[0] * scale, p[1] * scale, p[2] * scale};
        p = rotateZ(p, rz);
        p = rotateY(p, ry);
        p = rotateX(p, rx);
        return std::array<float, 3>{p[0] + translate[0], p[1] + translate[1],
                                    p[2] + translate[2]};
    };
    for (auto& quad : quads)
        for (auto& point : quad.points) point = transformPoint(point);

    // Normalize the model bounds into the unit cube project() expects
    // ([0,1] centered on 0.5), like Java's fixed GUI framing.
    float lo[3] = {1e30f, 1e30f, 1e30f};
    float hi[3] = {-1e30f, -1e30f, -1e30f};
    for (const auto& quad : quads)
        for (const auto& p : quad.points)
            for (int axis = 0; axis < 3; ++axis) {
                lo[axis] = std::min(lo[axis], p[axis]);
                hi[axis] = std::max(hi[axis], p[axis]);
            }
    float extent = 0.0f;
    for (int axis = 0; axis < 3; ++axis)
        extent = std::max(extent, hi[axis] - lo[axis]);
    if (extent < 1e-6f) return;
    const float fit = 0.8f / extent;
    const float center[3] = {(lo[0] + hi[0]) * 0.5f,
                             (lo[1] + hi[1]) * 0.5f,
                             (lo[2] + hi[2]) * 0.5f};
    // Painter depth along the isometric camera direction (4,3,5).
    const std::array<float, 3> campos{4.0f, 3.0f, 5.0f};
    for (auto& quad : quads) {
        quad.depth = 0.0f;
        for (auto& p : quad.points) {
            for (int axis = 0; axis < 3; ++axis)
                p[axis] = (p[axis] - center[axis]) * fit + 0.5f;
            quad.depth += p[0] * campos[0] + p[1] * campos[1] +
                          p[2] * campos[2];
        }
    }
    std::stable_sort(quads.begin(), quads.end(),
                     [](const GuiItemQuad& a, const GuiItemQuad& b) {
                         return a.depth < b.depth;
                     });

    // Same isometric projection as addBlockItem/addBlockModelItem.
    struct Point2 { float x; float y; };
    constexpr float invCameraLength = 1.0f / 7.0710678f;
    constexpr float invHorizontalLength = 1.0f / 6.4031242f;
    const std::array<float, 3> camera = {4.0f * invCameraLength,
                                         3.0f * invCameraLength,
                                         5.0f * invCameraLength};
    const std::array<float, 3> right = {5.0f * invHorizontalLength, 0.0f,
                                        -4.0f * invHorizontalLength};
    const std::array<float, 3> up = {
        camera[1] * right[2] - camera[2] * right[1],
        camera[2] * right[0] - camera[0] * right[2],
        camera[0] * right[1] - camera[1] * right[0]};
    const float pxScale = static_cast<float>(size) * 0.72f;
    const float centerX = static_cast<float>(x) + static_cast<float>(size) * 0.5f;
    const float centerY = static_cast<float>(y) + static_cast<float>(size) * 0.57f;
    const auto project = [&](const std::array<float, 3>& point) {
        const float localX = point[0] - 0.5f;
        const float localY = point[1] - 0.5f;
        const float localZ = point[2] - 0.5f;
        return Point2{
            centerX + (right[0] * localX + right[1] * localY + right[2] * localZ) * pxScale,
            centerY - (up[0] * localX + up[1] * localY + up[2] * localZ) * pxScale};
    };

    for (const GuiItemQuad& quad : quads) {
        const unsigned int textureId = loadTexture(quad.texture);
        if (batchTexture_ != static_cast<int>(textureId)) {
            flushGui();
            batchTexture_ = static_cast<int>(textureId);
            batchTextureKey_ = quad.texture;
        }
        std::array<Point2, 4> projected{};
        for (std::size_t i = 0; i < 4; ++i)
            projected[i] = project(quad.points[i]);
        const auto append = [&](int index) {
            appendVertex(guiVertices_, projected[index].x, projected[index].y,
                         1.0f, 1.0f, 1.0f, 1.0f,
                         quad.uvs[index][0], quad.uvs[index][1]);
        };
        append(0); append(1); append(2);
        append(0); append(2); append(3);
    }
}

void Renderer::addText(const std::string& text, int x, int y, unsigned int color, bool centered, int scale) {
    scale = std::max(scale, 1);

    // §-format sequences change the active color; everything else advances.
    int textWidth = 0;
    unsigned int activeColor = color;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t next = skipFormattingCode(text, i);
        if (next != i) {
            const int len = (text[i] == static_cast<char>(0xC2)) ? 2 : 1;
            const char code = text[i + len];
            if (code == 'r') activeColor = color;
            else activeColor = sectionSignColor(code, activeColor);
            i = next;
            continue;
        }
        uint32_t codepoint = 0;
        decodeUtf8(text, i, codepoint);
        const FontGlyph* glyph = fontProvider_.find(codepoint);
        if (glyph) textWidth += static_cast<int>(glyph->advance + 0.5f) * scale;
    }
    int cursorX = centered ? x - textWidth / 2 : x;
    activeColor = color;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t next = skipFormattingCode(text, i);
        if (next != i) {
            const int len = (text[i] == static_cast<char>(0xC2)) ? 2 : 1;
            const char code = text[i + len];
            if (code == 'r') activeColor = color;
            else activeColor = sectionSignColor(code, activeColor);
            i = next;
            continue;
        }
        uint32_t codepoint = 0;
        decodeUtf8(text, i, codepoint);
        const FontGlyph* glyph = fontProvider_.find(codepoint);
        if (glyph && glyph->hasImage) {
            const int glyphX = cursorX + scale;
            const int glyphY = y - (glyph->drawH - 8 * scale) / 2;
            addImage(glyph->texture, glyphX, glyphY, glyph->drawW * scale, glyph->drawH * scale,
                     glyph->u, glyph->v, glyph->w, glyph->h,
                     glyph->texW, glyph->texH, activeColor);
        }
        if (glyph) cursorX += static_cast<int>(glyph->advance + 0.5f) * scale;
    }
}

void Renderer::addRotatedText(const std::string& text, float pivotX, float pivotY,
                              float angleDegrees, float scale, unsigned int color) {
    if (scale <= 0.0f || text.empty()) return;
    const float radians = angleDegrees * PI / 180.0f;
    const float cosA = std::cos(radians);
    const float sinA = std::sin(radians);
    auto mapPoint = [&](float lx, float ly, float& sx, float& sy) {
        const float px = lx * scale, py = ly * scale;
        sx = pivotX + px * cosA - py * sinA;
        sy = pivotY + px * sinA + py * cosA;
    };

    // Measure at base size, mirroring addText's advance rounding.
    float textWidth = 0.0f;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t next = skipFormattingCode(text, i);
        if (next != i) { i = next; continue; }
        uint32_t codepoint = 0;
        decodeUtf8(text, i, codepoint);
        const FontGlyph* glyph = fontProvider_.find(codepoint);
        if (glyph) textWidth += static_cast<float>(static_cast<int>(glyph->advance + 0.5f));
    }

    // Local space: text centered horizontally, 8px line with top at y=-8
    // (Java drawCenteredString(0, -8) inside the transformed matrix).
    float cursorX = -textWidth / 2.0f;
    unsigned int activeColor = color;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t next = skipFormattingCode(text, i);
        if (next != i) {
            const int len = (text[i] == static_cast<char>(0xC2)) ? 2 : 1;
            const char code = text[i + len];
            if (code == 'r') activeColor = color;
            else activeColor = sectionSignColor(code, activeColor);
            i = next;
            continue;
        }
        uint32_t codepoint = 0;
        decodeUtf8(text, i, codepoint);
        const FontGlyph* glyph = fontProvider_.find(codepoint);
        if (glyph && glyph->hasImage) {
            const float gx = cursorX + 1.0f;
            const float gy = -8.0f - (glyph->drawH - 8) / 2.0f;
            const float gw = static_cast<float>(glyph->drawW);
            const float gh = static_cast<float>(glyph->drawH);
            const unsigned int texture = loadTexture(glyph->texture);
            if (batchTexture_ != static_cast<int>(texture)) {
                flushGui();
                batchTexture_ = static_cast<int>(texture);
                batchTextureKey_ = glyph->texture;
            }
            const float red = static_cast<float>((activeColor >> 16) & 0xff) / 255.0f;
            const float green = static_cast<float>((activeColor >> 8) & 0xff) / 255.0f;
            const float blue = static_cast<float>(activeColor & 0xff) / 255.0f;
            const float alpha = static_cast<float>((activeColor >> 24) & 0xff) / 255.0f;
            const float left = static_cast<float>(glyph->u) / glyph->texW;
            const float right = static_cast<float>(glyph->u + glyph->w) / glyph->texW;
            const float top = 1.0f - static_cast<float>(glyph->v) / glyph->texH;
            const float bottom = 1.0f - static_cast<float>(glyph->v + glyph->h) / glyph->texH;
            float x1, y1, x2, y2, x3, y3, x4, y4;
            mapPoint(gx, gy, x1, y1);
            mapPoint(gx + gw, gy, x2, y2);
            mapPoint(gx + gw, gy + gh, x3, y3);
            mapPoint(gx, gy + gh, x4, y4);
            appendVertex(guiVertices_, x1, y1, red, green, blue, alpha, left, top);
            appendVertex(guiVertices_, x2, y2, red, green, blue, alpha, right, top);
            appendVertex(guiVertices_, x3, y3, red, green, blue, alpha, right, bottom);
            appendVertex(guiVertices_, x1, y1, red, green, blue, alpha, left, top);
            appendVertex(guiVertices_, x3, y3, red, green, blue, alpha, right, bottom);
            appendVertex(guiVertices_, x4, y4, red, green, blue, alpha, left, bottom);
        }
        if (glyph) cursorX += static_cast<float>(static_cast<int>(glyph->advance + 0.5f));
    }
}

unsigned int Renderer::loadTexture(const std::string& asset) {
    return textureManager_->loadTexture(asset).getId();
}

void Renderer::loadPanorama() {
    static const std::vector<std::string> faces = {
        "minecraft/textures/gui/title/background/panorama_1.png",
        "minecraft/textures/gui/title/background/panorama_3.png",
        "minecraft/textures/gui/title/background/panorama_5.png",
        "minecraft/textures/gui/title/background/panorama_4.png",
        "minecraft/textures/gui/title/background/panorama_0.png",
        "minecraft/textures/gui/title/background/panorama_2.png"
    };
    textureManager_->loadCubeMap("minecraft/textures/gui/title/background/panorama", faces);
    panoramaLoaded_ = true;
}

void Renderer::updatePanoramaVertices(float panoramaTime) {
    const float aspectRatio = static_cast<float>(guiWidth_) / static_cast<float>(guiHeight_);
    const float halfFovRadians = 42.5f * PI / 180.0f;
    const float focalLength = 1.0f / std::tan(halfFovRadians);
    // TODO const float pitch = (std::sin(panoramaTime * 0.001f) * 5.0f - 10.0f) * PI / 180.0f;
    const float pitch = (std::sin(panoramaTime * 0.001f) * 5.0f - 10.0f) * PI / 180.0f;
    const float yaw = (-panoramaTime * 0.1f) * PI / 180.0f;
    constexpr std::array<std::array<float, 2>, 3> positions = {{{-1.0f, -1.0f}, {3.0f, -1.0f}, {-1.0f, 3.0f}}};

    std::array<float, 15> vertices{};
    for (std::size_t index = 0; index < positions.size(); ++index) {
        const auto& position = positions[index];
        std::array<float, 3> direction = {
            position[0] * aspectRatio,
            position[1],
            focalLength
        };
        direction = rotateX(direction, -PI - pitch);
        direction = rotateY(direction, -yaw);
        const std::size_t offset = index * 5;
        vertices[offset] = position[0];
        vertices[offset + 1] = position[1];
        vertices[offset + 2] = direction[0];
        vertices[offset + 3] = direction[1];
        vertices[offset + 4] = direction[2];
    }

    glBindBuffer(GL_ARRAY_BUFFER, panoramaVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_DYNAMIC_DRAW);
}

void Renderer::renderPanorama() {
    if (!panoramaLoaded_ || guiWidth_ <= 0 || guiHeight_ <= 0) return;
    flushGui();
    const auto elapsed = std::chrono::steady_clock::now() - panoramaStart_;
    const float panoramaTime = std::chrono::duration<float, std::milli>(elapsed).count() * 60.0f / 1000.0f;
    updatePanoramaVertices(panoramaTime);
    panoramaProgram_->use();
    panoramaProgram_->setUniform("panorama", 0);
    glActiveTexture(GL_TEXTURE0);
    textureManager_->bindTexture("minecraft/textures/gui/title/background/panorama");
    glBindVertexArray(panoramaVertexArray_);
    glDisable(GL_BLEND);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    batchTexture_ = -1;
}

}
