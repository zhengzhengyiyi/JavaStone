#include "render/FontProvider.h"

#include "util/text/JsonValue.h"

#include <png.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace Render {
namespace {

struct PngData {
    int width = 0;
    int height = 0;
    std::vector<png_byte> pixels; // RGBA, top row first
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
    return result;
}

// Java Identifier "minecraft:font/ascii.png" -> "minecraft/textures/font/ascii.png"
std::string textureIdFor(const std::string& identifier) {
    const std::string prefix = "minecraft:";
    std::string path = identifier;
    if (path.rfind(prefix, 0) == 0) path = path.substr(prefix.size());
    return "minecraft/textures/" + path;
}

std::vector<uint32_t> decodeCodePoints(const std::string& utf8) {
    std::vector<uint32_t> out;
    for (std::size_t i = 0; i < utf8.size();) {
        uint32_t cp = 0;
        decodeUtf8(utf8, i, cp);
        out.push_back(cp);
    }
    return out;
}

// Java TextureFont.findCharacterStartX: rightmost column in the cell holding a
// non-transparent pixel, counted from the cell's left edge (+1).
int findCharacterStartX(const PngData& image, int cellX, int cellY, int cellW, int cellH) {
    for (int x = cellW - 1; x >= 0; --x) {
        for (int y = 0; y < cellH; ++y) {
            const int px = (cellX + x) * 4;
            const int py = (cellY + y) * image.width * 4 + px;
            if (py + 3 < static_cast<int>(image.pixels.size()) && image.pixels[py + 3] != 0) {
                return x + 1;
            }
        }
    }
    return 0;
}

void addGlyph(std::unordered_map<uint32_t, FontGlyph>& glyphs, uint32_t cp, FontGlyph&& glyph) {
    if (cp == 0) return;
    glyphs.emplace(cp, std::move(glyph)); // first provider wins, like Java
}

// Java TextureFont.Loader (type "bitmap").
void loadBitmapProvider(std::unordered_map<uint32_t, FontGlyph>& glyphs,
                        const Texts::JsonValue& provider,
                        const std::filesystem::path& assetRoot) {
    const std::string file = provider.at("file").asString();
    const int height = provider.contains("height")
        ? static_cast<int>(provider.at("height").asNumber()) : 8;

    const PngData image = readPng(assetRoot / textureIdFor(file));

    std::vector<std::vector<uint32_t>> rows;
    for (const Texts::JsonValue& row : provider.at("chars").asArray()) {
        rows.push_back(decodeCodePoints(row.asString()));
    }
    if (rows.empty() || rows.front().empty()) return;

    const int cellW = image.width / static_cast<int>(rows.front().size());
    const int cellH = image.height / static_cast<int>(rows.size());
    const float scaleFactor = static_cast<float>(height) / static_cast<float>(cellH);
    const std::string texture = textureIdFor(file);

    for (std::size_t r = 0; r < rows.size(); ++r) {
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            const uint32_t cp = rows[r][c];
            if (cp == 0) continue;
            FontGlyph glyph;
            if (cp == 32) {
                // Java gives space a fixed 4px advance with no image.
                glyph.advance = 4.0f;
                addGlyph(glyphs, cp, std::move(glyph));
                continue;
            }
            const int cellX = static_cast<int>(c) * cellW;
            const int cellY = static_cast<int>(r) * cellH;
            const int startX = findCharacterStartX(image, cellX, cellY, cellW, cellH);
            glyph.texture = texture;
            glyph.u = cellX;
            glyph.v = cellY;
            glyph.w = cellW;
            glyph.h = cellH;
            glyph.drawW = static_cast<int>(cellW * scaleFactor + 0.5f);
            glyph.drawH = static_cast<int>(cellH * scaleFactor + 0.5f);
            glyph.texW = image.width;
            glyph.texH = image.height;
            glyph.advance = static_cast<float>(
                static_cast<int>(0.5f + startX * scaleFactor) + 1);
            glyph.hasImage = true;
            addGlyph(glyphs, cp, std::move(glyph));
        }
    }
}

// Java UnicodeTextureFont.Loader (type "legacy_unicode").
void loadUnicodeProvider(std::unordered_map<uint32_t, FontGlyph>& glyphs,
                         const Texts::JsonValue& provider,
                         const std::filesystem::path& assetRoot) {
    const std::string sizesId = provider.at("sizes").asString();
    const std::string templateId = provider.at("template").asString();

    const std::filesystem::path sizesPath = assetRoot / "minecraft" /
        sizesId.substr(sizesId.find(':') == std::string::npos ? 0 : sizesId.find(':') + 1);
    std::ifstream in(sizesPath, std::ios::binary);
    if (!in) return;
    std::vector<unsigned char> sizes(65536);
    in.read(reinterpret_cast<char*>(sizes.data()), sizes.size());
    if (in.gcount() != static_cast<std::streamsize>(sizes.size())) return;

    const std::string templatePath = templateId.substr(
        templateId.find(':') == std::string::npos ? 0 : templateId.find(':') + 1);

    char hex[3];
    for (uint32_t cp = 1; cp <= 0xFFFF; ++cp) {
        const unsigned char b = sizes[cp];
        const int start = (b >> 4) & 0xF;
        const int end = (b & 0xF) + 1;
        if (b == 0 || start > end) continue; // Java skips start > end

        std::snprintf(hex, sizeof(hex), "%02x", static_cast<int>(cp >> 8));
        const std::string pageFile = templatePath;
        const std::size_t pct = pageFile.find("%s");
        const std::string resolved = pct == std::string::npos
            ? pageFile : pageFile.substr(0, pct) + hex + pageFile.substr(pct + 2);
        const std::string texture = "minecraft/textures/" + resolved;

        const int width = end - start;
        FontGlyph glyph;
        glyph.texture = texture;
        glyph.u = static_cast<int>(cp % 16) * 16 + start;
        glyph.v = static_cast<int>((cp & 0xFF) / 16) * 16;
        glyph.w = width;
        glyph.h = 16;
        glyph.drawW = width / 2;
        glyph.drawH = 8;
        glyph.texW = 256;
        glyph.texH = 256;
        glyph.advance = static_cast<float>(width / 2 + 1);
        glyph.hasImage = width > 0;
        addGlyph(glyphs, cp, std::move(glyph));
    }
}

}

FontProvider FontProvider::load(const std::filesystem::path& assetRoot) {
    FontProvider provider;
    const std::filesystem::path jsonPath = assetRoot / "minecraft" / "font" / "default.json";
    std::ifstream in(jsonPath);
    if (!in) return provider;
    std::stringstream buffer;
    buffer << in.rdbuf();

    Texts::JsonValue root;
    try {
        root = Texts::JsonValue::parse(buffer.str());
    } catch (...) {
        return provider;
    }
    if (!root.isObject() || !root.contains("providers")) return provider;

    for (const Texts::JsonValue& entry : root.at("providers").asArray()) {
        if (!entry.isObject() || !entry.contains("type")) continue;
        const std::string& type = entry.at("type").asString();
        try {
            if (type == "bitmap") {
                loadBitmapProvider(provider.glyphs_, entry, assetRoot);
            } else if (type == "legacy_unicode") {
                loadUnicodeProvider(provider.glyphs_, entry, assetRoot);
            }
        } catch (...) {
            // A broken provider must not take down the whole font.
        }
    }
    return provider;
}

const FontGlyph* FontProvider::find(uint32_t codepoint) const {
    const auto it = glyphs_.find(codepoint);
    return it == glyphs_.end() ? nullptr : &it->second;
}

}
