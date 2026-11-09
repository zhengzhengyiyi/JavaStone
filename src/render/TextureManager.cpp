#include "render/TextureManager.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <png.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Render {
namespace {

struct PngData {
    int width = 0;
    int height = 0;
    std::vector<png_byte> pixels;
};

PngData readPng(const std::filesystem::path& path) {
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path.string().c_str())) {
        throw std::runtime_error("Could not read PNG " + path.string() + ": " + image.message);
    }
    image.format = PNG_FORMAT_RGBA;

    PngData result;
    result.width = static_cast<int>(image.width);
    result.height = static_cast<int>(image.height);
    result.pixels.resize(PNG_IMAGE_SIZE(image));
    if (!png_image_finish_read(&image, nullptr, result.pixels.data(), 0, nullptr)) {
        const std::string message = image.message;
        png_image_free(&image);
        throw std::runtime_error("Could not decode PNG " + path.string() + ": " + message);
    }
    png_image_free(&image);

    const std::size_t stride = static_cast<std::size_t>(result.width) * 4;
    std::vector<png_byte> row(stride);
    for (int y = 0; y < result.height / 2; ++y) {
        png_byte* top = result.pixels.data() + static_cast<std::size_t>(y) * stride;
        png_byte* bottom = result.pixels.data() + static_cast<std::size_t>(result.height - y - 1) * stride;
        std::copy(top, top + stride, row.begin());
        std::copy(bottom, bottom + stride, top);
        std::copy(row.begin(), row.end(), bottom);
    }
    return result;
}

}

TextureManager::Texture::Texture(std::uint32_t id, int width, int height, Kind kind)
    : id_(id), width_(width), height_(height), kind_(kind) {}

TextureManager::Texture::~Texture() { release(); }

TextureManager::Texture::Texture(Texture&& other) noexcept
    : id_(std::exchange(other.id_, 0)), width_(std::exchange(other.width_, 0)),
      height_(std::exchange(other.height_, 0)), kind_(other.kind_) {}

TextureManager::Texture& TextureManager::Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        release();
        id_ = std::exchange(other.id_, 0);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
        kind_ = other.kind_;
    }
    return *this;
}

std::uint32_t TextureManager::Texture::getId() const { return id_; }
int TextureManager::Texture::getWidth() const { return width_; }
int TextureManager::Texture::getHeight() const { return height_; }
TextureManager::Kind TextureManager::Texture::getKind() const { return kind_; }

void TextureManager::Texture::release() noexcept {
    if (id_ == 0) return;
    const GLuint texture = static_cast<GLuint>(id_);
    glDeleteTextures(1, &texture);
    id_ = 0;
    width_ = 0;
    height_ = 0;
}

TextureManager::TextureManager(std::filesystem::path assetRoot)
    : assetRoot_(std::move(assetRoot)) {}

TextureManager::~TextureManager() { clear(); }

const TextureManager::Texture& TextureManager::loadTexture(const std::string& resourceId) {
    if (const auto found = textures_.find(resourceId); found != textures_.end()) {
        if (found->second.getKind() != Kind::Texture2D) {
            throw std::logic_error("Resource is already registered as a cubemap: " + resourceId);
        }
        return found->second;
    }

    // Absolute or on-disk paths (e.g. a world's icon.png) bypass the asset root.
    const std::filesystem::path directPath(resourceId);
    if (directPath.is_absolute() || std::filesystem::exists(directPath)) {
        return loadTextureFile(directPath);
    }

    const PngData image = readPng(resolvePath(resourceId));
    if (resourceId == "minecraft/textures/font/ascii.png" && image.width == 128 && image.height == 128) {
        for (std::size_t codepoint = 0; codepoint < asciiGlyphAdvances_.size(); ++codepoint) {
            if (codepoint == ' ') {
                asciiGlyphAdvances_[codepoint] = 4;
                continue;
            }
            const int cellX = static_cast<int>(codepoint % 16) * 8;
            const int cellY = static_cast<int>(codepoint / 16) * 8;
            int rightmostPixel = -1;
            for (int x = 7; x >= 0 && rightmostPixel < 0; --x) {
                for (int y = 0; y < 8; ++y) {
                    const std::size_t alphaOffset =
                        (static_cast<std::size_t>(cellY + y) * image.width + cellX + x) * 4 + 3;
                    if (image.pixels[alphaOffset] != 0) {
                        rightmostPixel = x;
                        break;
                    }
                }
            }
            asciiGlyphAdvances_[codepoint] = rightmostPixel < 0 ? 4 : rightmostPixel + 2;
        }
        hasAsciiGlyphMetrics_ = true;
    }
    GLuint id = 0;
    glGenTextures(1, &id);
    if (id == 0) throw std::runtime_error("OpenGL failed to create texture " + resourceId);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data());
    return textures_.emplace(resourceId, Texture(id, image.width, image.height, Kind::Texture2D)).first->second;
}

const TextureManager::Texture& TextureManager::loadTextureFile(const std::filesystem::path& path) {
    const std::string key = path.string();
    if (const auto found = textures_.find(key); found != textures_.end()) {
        return found->second;
    }

    const PngData image = readPng(path);
    GLuint id = 0;
    glGenTextures(1, &id);
    if (id == 0) throw std::runtime_error("OpenGL failed to create texture " + key);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data());
    return textures_.emplace(key, Texture(id, image.width, image.height, Kind::Texture2D)).first->second;
}

const TextureManager::Texture& TextureManager::loadCubeMap(
    const std::string& resourceId, const std::vector<std::string>& facePaths) {
    if (facePaths.size() != 6) throw std::invalid_argument("A cubemap must have exactly six faces");
    if (const auto found = textures_.find(resourceId); found != textures_.end()) {
        if (found->second.getKind() != Kind::CubeMap) {
            throw std::logic_error("Resource is already registered as a 2D texture: " + resourceId);
        }
        return found->second;
    }

    int faceWidth = 0;
    int faceHeight = 0;
    GLuint id = 0;
    glGenTextures(1, &id);
    if (id == 0) throw std::runtime_error("OpenGL failed to create cubemap " + resourceId);

    try {
        glBindTexture(GL_TEXTURE_CUBE_MAP, id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        {
        const PngData firstFace = readPng(resolvePath(facePaths.front()));
        if (firstFace.width != firstFace.height) {
            throw std::runtime_error("Cubemap face must be square: " + facePaths.front());
        }
        faceWidth = firstFace.width;
        faceHeight = firstFace.height;
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, GL_RGBA8,
                     faceWidth, faceHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     firstFace.pixels.data());
        }

        for (std::size_t index = 1; index < facePaths.size(); ++index) {
            const PngData face = readPng(resolvePath(facePaths[index]));
            if (face.width != face.height) {
                throw std::runtime_error("Cubemap face must be square: " + facePaths[index]);
            }
            if (face.width != faceWidth || face.height != faceHeight) {
                throw std::runtime_error("Cubemap faces must have matching dimensions: " + facePaths[index]);
            }
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(index), 0, GL_RGBA8,
                         face.width, face.height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         face.pixels.data());
        }

        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        return textures_.emplace(resourceId, Texture(id, faceWidth, faceHeight, Kind::CubeMap)).first->second;
    } catch (...) {
        glDeleteTextures(1, &id);
        throw;
    }
}

const TextureManager::Texture* TextureManager::getTexture(const std::string& resourceId) const {
    const auto found = textures_.find(resourceId);
    return found == textures_.end() ? nullptr : &found->second;
}

int TextureManager::getAsciiGlyphAdvance(unsigned char codepoint) const {
    if (codepoint >= asciiGlyphAdvances_.size() || !hasAsciiGlyphMetrics_) return 8;
    return asciiGlyphAdvances_[codepoint];
}

void TextureManager::bindTexture(const std::string& resourceId) {
    const auto found = textures_.find(resourceId);
    if (found == textures_.end()) throw std::out_of_range("Texture is not loaded: " + resourceId);
    const GLenum target = found->second.getKind() == Kind::CubeMap ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
    glBindTexture(target, static_cast<GLuint>(found->second.getId()));
}

void TextureManager::destroyTexture(const std::string& resourceId) {
    textures_.erase(resourceId);
}

void TextureManager::clear() {
    textures_.clear();
}

std::size_t TextureManager::size() const { return textures_.size(); }

std::filesystem::path TextureManager::resolvePath(const std::string& resourceId) const {
    return assetRoot_ / resourceId;
}

}