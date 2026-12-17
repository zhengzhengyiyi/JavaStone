#pragma once

#include <array>
#include <cmath>

namespace Render {

// Per-frame world environment driving sky colour and the block lightmap:
// world time-of-day (ticks, 24000 = full day), rain/thunder gradients
// (0..1, Java World.rainGradient/thunderGradient) and the dimension.
struct EnvironmentState {
    double timeOfDayTicks = 6000.0; // noon
    // Unbounded world time-of-day (Java WorldProperties.getTimeOfDay raw
    // value — day count included). Moon phase derives from this:
    // (total/24000 % 8 + 8) % 8. Falls back to timeOfDayTicks when the
    // packet hasn't supplied a raw value yet.
    double totalTimeTicks = 6000.0;
    float rainLevel = 0.0f;
    float thunderLevel = 0.0f;
    int dimension = 0; // world::Dimension ordinal
    // Night-vision status effect strength (0..1): when > 0 the sky
    // ambient is raised to at least this value, like Java's lightmap
    // boost while NIGHT_VISION is active.
    float nightVision = 0.0f;
    // "Sky Time & Weather" option: the day/night cycle always renders;
    // only the rain/thunder contribution is gated by this flag.
    bool weatherEffects = true;

    // 0..1 daylight factor: 1 at noon, ~0 at midnight, 0.5 at dawn/dusk.
    // Mirrors the shape of Java's sky-angle brightness curve.
    float daylight() const {
        const double t = std::fmod(timeOfDayTicks, 24000.0) / 24000.0;
        const double s = std::sin(t * 6.283185307179586);
        return static_cast<float>(0.5 + 0.5 * s);
    }

    // Ambient light multiplier applied to sky light (the "lightmap" sky
    // factor). Floors above zero so nights stay readable, dims under
    // rain/thunder like Java's getRainGradient darkening.
    float skyAmbient() const {
        float ambient;
        if (dimension == 1) ambient = 0.10f;  // Nether: no sky
        else if (dimension == 2) ambient = 0.06f;  // End: near dark
        else {
            ambient = 0.10f + 0.90f * daylight();
            if (weatherEffects)
                ambient *= 1.0f - 0.45f * rainLevel - 0.25f * thunderLevel;
        }
        // Night vision raises the ambient floor in every dimension.
        ambient = std::max(ambient, nightVision);
        return std::max(0.03f, ambient);
    }

    // RGB multiplier for the sky gradient shader. Day = white (shader keeps
    // its palette), night = deep blue, rain = overcast grey, thunder darker.
    // Nether/End get their own fixed tints.
    std::array<float, 3> skyTint() const {
        if (dimension == 1) return {0.55f, 0.16f, 0.10f};   // Nether glow
        if (dimension == 2) return {0.03f, 0.03f, 0.05f};   // End void
        const float day = daylight();
        const float light = std::min(1.0f, day * 1.25f);
        // Night tint (deep blue) -> day white.
        float r = 0.05f + 0.95f * light;
        float g = 0.07f + 0.93f * light;
        float b = 0.16f + 0.84f * light;
        // Overcast grey pull + thunder darkening (weather-gated).
        const float rain = weatherEffects ? rainLevel : 0.0f;
        const float thunder = weatherEffects ? thunderLevel : 0.0f;
        const float grey = rain * 0.65f;
        r = r * (1.0f - grey) + 0.62f * grey;
        g = g * (1.0f - grey) + 0.68f * grey;
        b = b * (1.0f - grey) + 0.75f * grey;
        const float dim = 1.0f - 0.30f * thunder;
        return {r * dim, g * dim, b * dim};
    }
};

// Options that shape how EnvironmentState is consumed by the renderer.
struct RenderEnvironment {
    EnvironmentState env;
    bool dynamicLighting = true;  // block/sky light shading (shadows)
    bool smoothLighting = true;   // per-vertex gradients vs flat per-face
    // Java GameOptions.isFancyGraphicsOrBetter — selects FANCY cloud
    // sheets and the 10-wide (vs 5) weather streak grid.
    bool fancyGraphics = true;
};

} // namespace Render
