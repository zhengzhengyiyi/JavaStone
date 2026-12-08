#include "client/MapTextureCache.h"

#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include <png.h>

namespace Client {
namespace {

std::mutex g_mutex;
std::unordered_map<int, MapStateData> g_maps;
std::unordered_set<int> g_generated;

// MaterialColor RGB values (ids 0-63; ids 52-63 are undefined in 1.14 and
// never sent by servers). Index 0 is AIR — map bytes encode
// materialId*4 + shade, so COLORS[id] must line up with Java's table.
constexpr std::uint32_t kMaterialColors[64] = {
    0x000000, 0x7FB238, 0xF7E9A3, 0xC7C7C7, 0xFF0000, 0xA0A0FF, 0xA7A7A7,
    0x007C00,
    0xFFFFFF, 0xA4A8B8, 0x976D4D, 0x707070, 0x4040FF, 0x8F7748, 0xFFFCF5,
    0xD87F33, 0xB24CD8, 0x6699D8, 0xE5E533, 0x7FCC19, 0xF27FA5, 0x4C4C4C,
    0x999999, 0x4C7F99, 0x7F3FB2, 0x334CB2, 0x664C33, 0x667F33, 0x993333,
    0x191919, 0xFAEE4D, 0x5CDBD5, 0x4A80FF, 0x00D93A, 0x815631, 0x700200,
    0xD1B1A1, 0x9F5224, 0x95576C, 0x706C8A, 0xBA8524, 0x677535, 0xA04D4E,
    0x392923, 0x876B62, 0x575C5C, 0x7A4958, 0x4C3E5C, 0x4C3223, 0x4C522A,
    0x8E3C2E, 0x251610, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000,
    0x000000, 0x000000, 0x000000, 0x000000, 0x000000, 0x000000,
};

// MaterialColor.getRenderColor: shade picks a brightness factor.
void shadeColor(std::uint32_t rgb, int shade, std::uint8_t& r,
                std::uint8_t& g, std::uint8_t& b) {
    const int factor = shade == 3 ? 135 : shade == 2 ? 255 : shade == 1 ? 220 : 180;
    r = static_cast<std::uint8_t>(((rgb >> 16) & 0xFF) * factor / 255);
    g = static_cast<std::uint8_t>(((rgb >> 8) & 0xFF) * factor / 255);
    b = static_cast<std::uint8_t>((rgb & 0xFF) * factor / 255);
}

std::filesystem::path mapPngPath(int mapId) {
    return std::filesystem::current_path() / "javastone" / "maps" /
           ("map_" + std::to_string(mapId) + ".png");
}

} // namespace

void applyMapUpdate(int mapId, int scale, int startX, int startZ,
                    int width, int height,
                    const std::uint8_t* colors, std::size_t colorCount) {
    if (width <= 0 || height <= 0 || !colors) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    MapStateData& state = g_maps[mapId];
    state.scale = scale;
    state.hasData = true;
    for (int y = 0; y < height && y < 128; ++y) {
        for (int x = 0; x < width && x < 128; ++x) {
            const std::size_t src = static_cast<std::size_t>(x + y * width);
            const int dx = startX + x;
            const int dy = startZ + y;
            if (dx < 0 || dx >= 128 || dy < 0 || dy >= 128) continue;
            if (src >= colorCount) break;
            state.colors[dy * 128 + dx] = colors[src];
        }
    }
    // New pixel data invalidates any previously rasterized PNG.
    g_generated.erase(mapId);
}

const MapStateData* findMapState(int mapId) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto it = g_maps.find(mapId);
    return it != g_maps.end() && it->second.hasData ? &it->second : nullptr;
}

std::string mapIconPath(int mapId) {
    MapStateData snapshot;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto it = g_maps.find(mapId);
        if (it == g_maps.end() || !it->second.hasData) return {};
        snapshot = it->second;
        if (g_generated.count(mapId)) {
            const auto path = mapPngPath(mapId);
            if (std::filesystem::exists(path)) {
                return path.string();
            }
            g_generated.erase(mapId);
        }
    }

    // Rasterize like Java MapRenderer.MapTexture.updateTexture: index < 4 is
    // the transparent checker, otherwise MaterialColor.COLORS[idx].renderColor.
    std::vector<std::uint8_t> rgba(128 * 128 * 4);
    for (int y = 0; y < 128; ++y) {
        for (int x = 0; x < 128; ++x) {
            const std::uint8_t v = snapshot.colors[y * 128 + x];
            std::uint8_t* px = rgba.data() + (y * 128 + x) * 4;
            if (v < 4) {
                px[3] = static_cast<std::uint8_t>(((x + y) & 1) * 8 + 16);
            } else {
                std::uint8_t r, g, b;
                shadeColor(kMaterialColors[v >> 2], v & 3, r, g, b);
                px[0] = r; px[1] = g; px[2] = b; px[3] = 0xFF;
            }
        }
    }

    const std::filesystem::path path = mapPngPath(mapId);
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = 128;
    image.height = 128;
    image.format = PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&image, path.string().c_str(), 0,
                                 rgba.data(), 0, nullptr)) {
        return {};
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    g_generated.insert(mapId);
    return path.string();
}

} // namespace Client
