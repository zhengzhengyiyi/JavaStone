#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Render {

class TextureManager {
public:
    enum class Kind { Texture2D, CubeMap };

    class Texture {
    public:
        Texture() = default;
        ~Texture();
        Texture(const Texture&) = delete;
        Texture& operator=(const Texture&) = delete;
        Texture(Texture&& other) noexcept;
        Texture& operator=(Texture&& other) noexcept;

        std::uint32_t getId() const;
        int getWidth() const;
        int getHeight() const;
        Kind getKind() const;

    private:
        friend class TextureManager;
        Texture(std::uint32_t id, int width, int height, Kind kind);
        void release() noexcept;

        std::uint32_t id_ = 0;
        int width_ = 0;
        int height_ = 0;
        Kind kind_ = Kind::Texture2D;
    };

    explicit TextureManager(std::filesystem::path assetRoot);
    ~TextureManager();
    TextureManager(const TextureManager&) = delete;
    TextureManager& operator=(const TextureManager&) = delete;

    const Texture& loadTexture(const std::string& resourceId);
    // Loads a PNG from an arbitrary filesystem path (e.g. a world's icon.png),
    // cached under the path string. Used for textures outside the asset root.
    const Texture& loadTextureFile(const std::filesystem::path& path);
    const Texture& loadCubeMap(const std::string& resourceId,
                               const std::vector<std::string>& facePaths);
    const Texture* getTexture(const std::string& resourceId) const;
    int getAsciiGlyphAdvance(unsigned char codepoint) const;
    void bindTexture(const std::string& resourceId);
    void destroyTexture(const std::string& resourceId);
    void clear();
    std::size_t size() const;

private:
    std::filesystem::path resolvePath(const std::string& resourceId) const;

    std::filesystem::path assetRoot_;
    std::unordered_map<std::string, Texture> textures_;
    std::array<int, 128> asciiGlyphAdvances_{};
    bool hasAsciiGlyphMetrics_ = false;
};

}