#include "render/Renderer.h"
#include "render/ShaderProgram.h"
#include "render/Camera.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <algorithm>
#include <array>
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

}

Renderer::Renderer() = default;
Renderer::~Renderer() { shutdown(); }

void Renderer::initialize(const std::filesystem::path& assetRoot) {
    assetRoot_ = assetRoot;
    textureManager_ = std::make_unique<TextureManager>(assetRoot_);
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
        loadTexture("minecraft/textures/font/ascii.png");
        int width = 0;
        for (std::size_t i = 0; i < text.size();) {
            const std::size_t next = skipFormattingCode(text, i);
            if (next != i) {
                i = next;
                continue;
            }
            width += textureManager_->getAsciiGlyphAdvance(
                static_cast<unsigned char>(text[i])) * std::max(scale, 1);
            ++i;
        }
        return width;
    };
    context.image = [this](const std::string& asset, int x, int y, int width, int height,
                           int u, int v, int sourceWidth, int sourceHeight,
                           int textureWidth, int textureHeight, unsigned int tint) {
        addImage(asset, x, y, width, height, u, v, sourceWidth, sourceHeight,
                 textureWidth, textureHeight, tint);
    };
    context.blockItem = [this](const std::string& topTexture, const std::string& xSideTexture,
                               const std::string& zSideTexture, int x, int y, int size) {
        addBlockItem(topTexture, xSideTexture, zSideTexture, x, y, size);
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
                                       yawDegrees, 0.0f, 0.0f, false);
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

void Renderer::addText(const std::string& text, int x, int y, unsigned int color, bool centered, int scale) {
    scale = std::max(scale, 1);
    const std::string fontAsset = "minecraft/textures/font/ascii.png";
    loadTexture(fontAsset);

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
        const unsigned char character = static_cast<unsigned char>(text[i]);
        textWidth += textureManager_->getAsciiGlyphAdvance(character) * scale;
        ++i;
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
        const unsigned char character = static_cast<unsigned char>(text[i]);
        if (character >= 32 && character < 128) {
            addImage("minecraft/textures/font/ascii.png", cursorX + scale, y, 7 * scale, 8 * scale,
                     (character % 16) * 8 + 0, (character / 16) * 8, 7, 8, 128, 128, activeColor);
        }
        cursorX += textureManager_->getAsciiGlyphAdvance(character) * scale;
        ++i;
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
