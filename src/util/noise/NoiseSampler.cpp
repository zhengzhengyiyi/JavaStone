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

// ============================================================
// SimplexNoiseSampler
// ============================================================

namespace {
// Java SimplexNoiseSampler.gradients
constexpr int kSimplexGradients[16][3] = {
    {1, 1, 0}, {-1, 1, 0}, {1, -1, 0}, {-1, -1, 0},
    {1, 0, 1}, {-1, 0, 1}, {1, 0, -1}, {-1, 0, -1},
    {0, 1, 1}, {0, -1, 1}, {0, 1, -1}, {0, -1, -1},
    {1, 1, 0}, {0, -1, 1}, {-1, 1, 0}, {0, -1, -1}
};
constexpr double kSqrt3 = 1.7320508075688772;   // Math.sqrt(3.0)
constexpr double kSkew2D  = 0.5 * (kSqrt3 - 1.0);
constexpr double kUnskew2D = (3.0 - kSqrt3) / 6.0;

inline double simplexDot(const int* g, double x, double y, double z) {
    return static_cast<double>(g[0]) * x + static_cast<double>(g[1]) * y +
           static_cast<double>(g[2]) * z;
}
} // namespace

SimplexNoiseSampler::SimplexNoiseSampler(Random& random) {
    originX = random.nextDouble() * 256.0;
    originY = random.nextDouble() * 256.0;
    originZ = random.nextDouble() * 256.0;
    for (int i = 0; i < 256; ++i) permutations_[i] = i;
    for (int i = 0; i < 256; ++i) {
        const int j = random.nextInt(256 - i);
        const int k = permutations_[i];
        permutations_[i] = permutations_[j + i];
        permutations_[j + i] = k;
    }
    // Java keeps a 512-entry array: permutations[i+256] = permutations[i].
    for (int i = 0; i < 256; ++i) permutations_[i + 256] = permutations_[i];
}

double SimplexNoiseSampler::sample(double x, double y) const {
    const double d = (x + y) * kSkew2D;
    const int i = jfloor(x + d);
    const int j = jfloor(y + d);
    const double e = static_cast<double>(i + j) * kUnskew2D;
    const double fx = static_cast<double>(i) - e;   // Java f
    const double gx = static_cast<double>(j) - e;   // Java g
    const double h = x - fx;
    const double k = y - gx;
    int l, m;
    if (h > k) { l = 1; m = 0; } else { l = 0; m = 1; }
    const double n = h - static_cast<double>(l) + kUnskew2D;
    const double o = k - static_cast<double>(m) + kUnskew2D;
    const double p = h - 1.0 + 2.0 * kUnskew2D;
    const double q = k - 1.0 + 2.0 * kUnskew2D;
    const int r = i & 0xFF;
    const int s = j & 0xFF;
    const int t = getGradient(r + getGradient(s)) % 12;
    const int u = getGradient(r + l + getGradient(s + m)) % 12;
    const int v = getGradient(r + 1 + getGradient(s + 1)) % 12;

    auto grad = [&](int hash, double gx_, double gy_, double d_) -> double {
        double e_ = d_ - gx_ * gx_ - gy_ * gy_;   // z = 0
        if (e_ < 0.0) return 0.0;
        e_ *= e_;
        return e_ * e_ * simplexDot(kSimplexGradients[hash], gx_, gy_, 0.0);
    };
    const double w  = grad(t, h, k, 0.5);
    const double z  = grad(u, n, o, 0.5);
    const double aa = grad(v, p, q, 0.5);
    return 70.0 * (w + z + aa);
}

// ============================================================
// OctaveSimplexNoiseSampler
// ============================================================

OctaveSimplexNoiseSampler::OctaveSimplexNoiseSampler(Random& random, int octaveCount)
    : octaveCount_(octaveCount) {
    octaveSamplers_.reserve(octaveCount);
    for (int i = 0; i < octaveCount; ++i)
        octaveSamplers_.push_back(new SimplexNoiseSampler(random));
}

OctaveSimplexNoiseSampler::~OctaveSimplexNoiseSampler() {
    for (auto* p : octaveSamplers_) delete p;
}

double OctaveSimplexNoiseSampler::sample(double x, double y, bool bl) const {
    double d = 0.0;
    double e = 1.0;
    for (int i = 0; i < octaveCount_; ++i) {
        const SimplexNoiseSampler* s = octaveSamplers_[i];
        d += s->sample(x * e + (bl ? s->originX : 0.0),
                       y * e + (bl ? s->originY : 0.0)) / e;
        e /= 2.0;
    }
    return d;
}

double OctaveSimplexNoiseSampler::sample(double x, double y, double z, double w) const {
    (void)z; (void)w;
    return sample(x, y, true) * 0.55;
}

} // namespace noise
} // namespace util
