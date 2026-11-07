#include "util/noise/NoiseSampler.h"

#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace util {
namespace noise {

// ============================================================
// Gradient table — matches SimplexNoiseSampler.gradients in Java
// ============================================================
static constexpr int GRAD[16][3] = {
    { 1, 1, 0}, {-1, 1, 0}, { 1,-1, 0}, {-1,-1, 0},
    { 1, 0, 1}, {-1, 0, 1}, { 1, 0,-1}, {-1, 0,-1},
    { 0, 1, 1}, { 0,-1, 1}, { 0, 1,-1}, { 0,-1,-1},
    { 1, 1, 0}, { 0,-1, 1}, {-1, 1, 0}, { 0,-1,-1}
};

static double gradDot(int hash, double x, double y, double z) {
    const int* g = GRAD[hash & 0xF];
    return g[0] * x + g[1] * y + g[2] * z;
}

// lerp / lerp2 / lerp3 matching MathHelper
static double lerp(double t, double a, double b) { return a + t * (b - a); }
static double lerp2(double tx, double ty, double a, double b, double c, double d) {
    return lerp(ty, lerp(tx, a, b), lerp(tx, c, d));
}
static double lerp3(double tx, double ty, double tz,
                    double a, double b, double c, double d,
                    double e, double f, double g, double h) {
    return lerp(tz, lerp2(tx, ty, a, b, c, d), lerp2(tx, ty, e, f, g, h));
}

// Java MathHelper.floor (rounds toward negative infinity)
static int jfloor(double d) {
    int i = static_cast<int>(d);
    return d < i ? i - 1 : i;
}

// ============================================================
// PerlinNoiseSampler
// ============================================================

PerlinNoiseSampler::PerlinNoiseSampler(Random& random) {
    // Java: originX = random.nextDouble() * 256.0  (3 doubles consumed)
    originX = random.nextDouble() * 256.0;
    originY = random.nextDouble() * 256.0;
    originZ = random.nextDouble() * 256.0;

    // Java: for i in [0,255]: permutations[i] = (byte)i
    for (int i = 0; i < 256; ++i) permutations_[i] = static_cast<uint8_t>(i);

    // Java: for i in [0,255]: j = random.nextInt(256-i); swap(perm[i], perm[i+j])
    for (int i = 0; i < 256; ++i) {
        int j = random.nextInt(256 - i);    // range [0, 255-i]
        uint8_t tmp = permutations_[i];
        permutations_[i]     = permutations_[i + j];
        permutations_[i + j] = tmp;
    }
    // Total random calls per sampler: 3 nextDouble + 256 nextInt = 259 calls
}

int PerlinNoiseSampler::getGradient(int hash) const {
    // Java: permutations[hash & 0xFF] & 0xFF  (byte treated as unsigned)
    return permutations_[hash & 0xFF] & 0xFF;
}

double PerlinNoiseSampler::grad(int hash, double x, double y, double z) {
    return gradDot(hash, x, y, z);
}

double PerlinNoiseSampler::sampleCore(int sx, int sy, int sz,
                                      double lx, double ly, double lz,
                                      double fx, double fy, double fz) const {
    // Java's 9-arg sample — exact translation
    int i  = getGradient(sx)     + sy;
    int j  = getGradient(i)      + sz;
    int k  = getGradient(i + 1)  + sz;
    int l  = getGradient(sx + 1) + sy;
    int m  = getGradient(l)      + sz;
    int n  = getGradient(l + 1)  + sz;

    double d = grad(getGradient(j),     lx,       ly,       lz);
    double e = grad(getGradient(m),     lx - 1.0, ly,       lz);
    double f = grad(getGradient(k),     lx,       ly - 1.0, lz);
    double g = grad(getGradient(n),     lx - 1.0, ly - 1.0, lz);
    double h = grad(getGradient(j + 1), lx,       ly,       lz - 1.0);
    double o = grad(getGradient(m + 1), lx - 1.0, ly,       lz - 1.0);
    double p = grad(getGradient(k + 1), lx,       ly - 1.0, lz - 1.0);
    double q = grad(getGradient(n + 1), lx - 1.0, ly - 1.0, lz - 1.0);

    return lerp3(fx, fy, fz, d, e, f, g, h, o, p, q);
}

double PerlinNoiseSampler::sample(double x, double y, double z,
                                   double yScale, double yMax) const {
    double f = x + originX;
    double g = y + originY;
    double h = z + originZ;

    int sx = jfloor(f);
    int sy = jfloor(g);
    int sz = jfloor(h);

    double lx = f - sx;
    double ly = g - sy;
    double lz = h - sz;

    double fx = perlinFade(lx);
    double fy = perlinFade(ly);
    double fz = perlinFade(lz);

    // Y quantization: Java's d/e (yScale/yMax) parameters
    double s = 0.0;
    if (yScale != 0.0) {
        double r = (yMax < ly) ? yMax : ly;          // min(yMax, localY)
        s = static_cast<double>(jfloor(r / yScale)) * yScale;
    }

    return sampleCore(sx, sy, sz, lx, ly - s, lz, fx, fy, fz);
}

// ============================================================
// OctavePerlinNoiseSampler
// ============================================================

OctavePerlinNoiseSampler::OctavePerlinNoiseSampler(Random& random, int octaveCount) {
    octaves_.reserve(octaveCount);
    for (int i = 0; i < octaveCount; ++i)
        octaves_.push_back(new PerlinNoiseSampler(random));
}

OctavePerlinNoiseSampler::~OctavePerlinNoiseSampler() {
    for (auto* p : octaves_) delete p;
}

double OctavePerlinNoiseSampler::maintainPrecision(double d) {
    // Java: d - lfloor(d / 3.3554432E7 + 0.5) * 3.3554432E7
    constexpr double RANGE = 3.3554432E7;   // 2^25
    return d - static_cast<double>(static_cast<int64_t>(std::floor(d / RANGE + 0.5))) * RANGE;
}

double OctavePerlinNoiseSampler::sample(double x, double y, double z,
                                         double yScale, double yMax, bool bl) const {
    double result = 0.0;
    double g = 1.0;   // Java's g — starts at 1, halves each octave
    for (const PerlinNoiseSampler* ps : octaves_) {
        if (!ps) continue; // defensive: never sample a null octave
        double scaledY = bl ? -ps->originY : maintainPrecision(y * g);
        result += ps->sample(
            maintainPrecision(x * g),
            scaledY,
            maintainPrecision(z * g),
            yScale * g,
            yMax   * g
        ) / g;
        g /= 2.0;
    }
    return result;
}

} // namespace noise
} // namespace util
