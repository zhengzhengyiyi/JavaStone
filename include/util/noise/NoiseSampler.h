#pragma once

#include "util/Random.h"
#include <cstdint>
#include <utility>
#include <vector>

namespace util {
namespace noise {

// ============================================================
// PerlinNoiseSampler
// Exact port of net.minecraft.util.math.noise.PerlinNoiseSampler.
// Takes a Random (Java LCG) and consumes it for initialization.
// ============================================================
class PerlinNoiseSampler {
public:
    // Takes the same Random reference Java uses — advances it in place.
    explicit PerlinNoiseSampler(Random& random);

    // 5-arg sample matching Java's public sample(x, y, z, yScale, yMax).
    double sample(double x, double y, double z, double yScale, double yMax) const;

    // Convenience: yScale=0, yMax=0
    double sample(double x, double y, double z) const { return sample(x, y, z, 0.0, 0.0); }

    // Public fields matching Java (used by OctavePerlinNoiseSampler bl=true path)
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;

private:
    // Java: byte[256].  We store as uint8 and mask on access.
    uint8_t permutations_[256] = {};

    int getGradient(int hash) const;
    static double grad(int hash, double x, double y, double z);
    // 9-arg core (called after Y quantization)
    double sampleCore(int sx, int sy, int sz,
                      double lx, double ly, double lz,
                      double fx, double fy, double fz) const;
    static double perlinFade(double t) {
        return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    }
};

// ============================================================
// OctavePerlinNoiseSampler
// Exact port of net.minecraft.util.math.noise.OctavePerlinNoiseSampler.
// ============================================================
class OctavePerlinNoiseSampler {
public:
    // Java: OctavePerlinNoiseSampler(Random random, int octaveCount)
    OctavePerlinNoiseSampler(Random& random, int octaveCount);
    ~OctavePerlinNoiseSampler();
    OctavePerlinNoiseSampler(const OctavePerlinNoiseSampler&) = delete;
    OctavePerlinNoiseSampler& operator=(const OctavePerlinNoiseSampler&) = delete;
    OctavePerlinNoiseSampler(OctavePerlinNoiseSampler&& o) noexcept
        : octaves_(std::move(o.octaves_)) {}
    OctavePerlinNoiseSampler& operator=(OctavePerlinNoiseSampler&& o) noexcept {
        if (this != &o) {
            for (auto* p : octaves_) delete p;
            octaves_ = std::move(o.octaves_);
        }
        return *this;
    }

    // Java: sample(x, y, z, yScale, yMax, bl)
    double sample(double x, double y, double z,
                  double yScale = 0.0, double yMax = 0.0, bool bl = false) const;

    // Direct octave access (used by SurfaceChunkGenerator.sampleNoise)
    PerlinNoiseSampler* getOctave(int index) const {
        return (index >= 0 && index < static_cast<int>(octaves_.size())) ? octaves_[index] : nullptr;
    }
    int octaveCount() const { return static_cast<int>(octaves_.size()); }

    // Java: static double maintainPrecision(double d)
    static double maintainPrecision(double d);

private:
    std::vector<PerlinNoiseSampler*> octaves_;
};

// ============================================================
// SimplexNoiseSampler
// Exact port of net.minecraft.util.math.noise.SimplexNoiseSampler
// (2-D sample variant — the only one vanilla uses).
// ============================================================
class SimplexNoiseSampler {
public:
    explicit SimplexNoiseSampler(Random& random);

    double sample(double x, double y) const;

    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;

private:
    int permutations_[512] = {};
    int getGradient(int hash) const { return permutations_[hash & 0xFF]; }
};

// ============================================================
// OctaveSimplexNoiseSampler
// Exact port of net.minecraft.util.math.noise.OctaveSimplexNoiseSampler.
// Used for SurfaceChunkGenerator.surfaceDepthNoise when
// useSimplexNoise=true (the Overworld).
// ============================================================
class OctaveSimplexNoiseSampler {
public:
    OctaveSimplexNoiseSampler(Random& random, int octaveCount);
    ~OctaveSimplexNoiseSampler();
    OctaveSimplexNoiseSampler(const OctaveSimplexNoiseSampler&) = delete;
    OctaveSimplexNoiseSampler& operator=(const OctaveSimplexNoiseSampler&) = delete;
    OctaveSimplexNoiseSampler(OctaveSimplexNoiseSampler&&) = default;
    OctaveSimplexNoiseSampler& operator=(OctaveSimplexNoiseSampler&&) = default;

    // Java NoiseSampler 4-arg: sample(x, y, z, w) -> sample(x,y,true)*0.55
    // (z and w are ignored by Java's implementation).
    double sample(double x, double y, double z, double w) const;

private:
    double sample(double x, double y, bool bl) const;

    std::vector<SimplexNoiseSampler*> octaveSamplers_;
    int octaveCount_ = 0;
};

} // namespace noise
} // namespace util
