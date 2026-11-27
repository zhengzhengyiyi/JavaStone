#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace Client {

// Client-side store for Java MapState data received via MapUpdateS2CPacket.
// Map colors live in a 128x128 grid of material-color indices; filled_map
// inventory icons are rendered by rasterizing that grid to a PNG on demand.
struct MapStateData {
    int scale = 0;
    std::array<std::uint8_t, 128 * 128> colors{};
    bool hasData = false;
};

void applyMapUpdate(int mapId, int scale, int startX, int startZ,
                    int width, int height,
                    const std::uint8_t* colors, std::size_t colorCount);
const MapStateData* findMapState(int mapId);
// Lazily rasterizes the map to minecraft/maps/map_<id>.png and returns its
// absolute path for DrawContext::image. Empty string when no data exists.
std::string mapIconPath(int mapId);

} // namespace Client
