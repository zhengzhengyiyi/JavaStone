#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>

namespace Render {

// One renderable glyph, mirroring Java's RenderableGlyph: a source rect in a
// font texture plus the size it is drawn at and its advance width.
struct FontGlyph {
    std::string texture;
    int u = 0;
    int v = 0;
    int w = 0;
    int h = 0;
    int drawW = 0;
    int drawH = 0;
    int texW = 0;
    int texH = 0;
    float advance = 0.0f;
    bool hasImage = false;
};

// Java FontManager/TextHandler equivalent: loads assets/minecraft/font/*.json
// font storages and resolves codepoints to glyphs provider-by-provider.
class FontProvider {
public:
    static FontProvider load(const std::filesystem::path& assetRoot);

    const FontGlyph* find(uint32_t codepoint) const;

private:
    std::unordered_map<uint32_t, FontGlyph> glyphs_;
};

// Decodes one UTF-8 codepoint starting at `index`; returns false at end or on
// invalid input (index is advanced past the sequence either way).
inline bool decodeUtf8(const std::string& text, std::size_t& index, uint32_t& codepoint) {
    if (index >= text.size()) return false;
    const unsigned char first = static_cast<unsigned char>(text[index]);
    if (first < 0x80) {
        codepoint = first;
        ++index;
        return true;
    }
    int length = 0;
    uint32_t value = 0;
    if ((first & 0xE0) == 0xC0) { length = 2; value = first & 0x1F; }
    else if ((first & 0xF0) == 0xE0) { length = 3; value = first & 0x0F; }
    else if ((first & 0xF8) == 0xF0) { length = 4; value = first & 0x07; }
    else {
        codepoint = 0xFFFD;
        ++index;
        return true;
    }
    if (index + static_cast<std::size_t>(length) > text.size()) {
        codepoint = 0xFFFD;
        index = text.size();
        return true;
    }
    for (int i = 1; i < length; ++i) {
        const unsigned char next = static_cast<unsigned char>(text[index + i]);
        if ((next & 0xC0) != 0x80) {
            codepoint = 0xFFFD;
            index += i;
            return true;
        }
        value = (value << 6) | (next & 0x3F);
    }
    index += length;
    codepoint = value;
    return true;
}

}
