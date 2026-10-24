#include "util/noise/NoiseSampler.h"
#include "util/Random.h"
#include <cmath>
#include <random>

namespace util {
namespace noise {

// ========================================
// PerlinNoiseSampler Implementation
// ========================================

PerlinNoiseSampler::PerlinNoiseSampler(const std::vector<int>& octaves) {
    // Initialize with default seed
    int64_t seed = 0;
    PerlinNoiseSampler(seed, octaves);
}

PerlinNoiseSampler::PerlinNoiseSampler(int64_t seed, const std::vector<int>& octaves) {
    // Initialize permutations table
    permutations_.resize(256);
    for (int i = 0; i < 256; i++) {
        permutations_[i] = i;
    }
    
    // Shuffle using seed
    std::mt19937_64 rng(seed);
    for (int i = 255; i > 0; i--) {
        std::uniform_int_distribution<int> dist(0, i);
        int j = dist(rng);
        std::swap(permutations_[i], permutations_[j]);
    }
    
    // Duplicate for overflow
    permutations_.insert(permutations_.end(), permutations_.begin(), permutations_.end());
    
    field_35834.resize(256);
    for (int i = 0; i < 256; i++) {
        field_35834[i] = std::sin(i * 3.141592653589793 / 256.0 * 2.0);
    }
    
    field_35835 = octaves.empty() ? 0 : octaves[0];
    field_35836 = octaves.size() > 1 ? octaves[1] : 0;
}

double PerlinNoiseSampler::sample(double x, double y, double z) {
    return sample(x, y, z, 0.0, 0.0);
}

double PerlinNoiseSampler::sample(double x, double y) {
    return sample(x, y, 0.0, 0.0, 0.0);
}

double PerlinNoiseSampler::sample(double x, double y, double z, double d, double e) {
    double f = x + 103.0;
    double g = y + 103.0;
    double h = z + 103.0;
    int i = (int)std::floor(f);
    int j = (int)std::floor(g);
    int k = (int)std::floor(h);
    double l = f - i;
    double m = g - j;
    double n = h - k;
    
    if (d >= 0.0 && e >= 0.0) {
        double o = std::min(l, m);
        o = std::min(o, n);
        if (o < 0.0) {
            l += 1.0;
            m += 1.0;
            n += 1.0;
        }
    }
    
    l = method_20338(l);
    m = method_20338(m);
    n = method_20338(n);
    
    double p = permutations_[i & 255];
    double q = permutations_[(i + 1) & 255];
    double r = permutations_[j & 255];
    double s = permutations_[(j + 1) & 255];
    double t = permutations_[k & 255];
    double u = permutations_[(k + 1) & 255];
    
    double v = method_20337(l, m, n, d, e);
    double w = method_20337(1.0 - l, m, n, d, e);
    double aa = method_20337(l, 1.0 - m, n, d, e);
    double ab = method_20337(1.0 - l, 1.0 - m, n, d, e);
    double ac = method_20337(l, m, 1.0 - n, d, e);
    double ad = method_20337(1.0 - l, m, 1.0 - n, d, e);
    double ae = method_20337(l, 1.0 - m, 1.0 - n, d, e);
    double af = method_20337(1.0 - l, 1.0 - m, 1.0 - n, d, e);
    
    double ag = method_20339(l);
    double ah = method_20339(m);
    double ai = method_20339(n);
    
    return ((v * ag + w * (1.0 - ag)) * ah + (aa * ag + ab * (1.0 - ag)) * (1.0 - ah)) * ai +
           ((ac * ag + ad * (1.0 - ag)) * ah + (ae * ag + af * (1.0 - ag)) * (1.0 - ah)) * (1.0 - ai);
}

double PerlinNoiseSampler::method_20337(double x, double y, double z, double d, double e) {
    return method_20340(x) * method_20340(y) * method_20340(z);
}

double PerlinNoiseSampler::method_20338(double d) {
    return d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
}

double PerlinNoiseSampler::method_20339(double d) {
    return d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
}

double PerlinNoiseSampler::method_20340(double d) {
    return d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
}

double PerlinNoiseSampler::method_20341(double d) {
    return d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
}

void PerlinNoiseSampler::method_20334(double x, double y, double z, double* d, double e) {
    // Placeholder
}

void PerlinNoiseSampler::method_20335(double x, double y, double z, double* d, double e) {
    // Placeholder
}

// ========================================
// OctavePerlinNoiseSampler Implementation
// ========================================

OctavePerlinNoiseSampler::OctavePerlinNoiseSampler(Random* random, const std::vector<int>& octaves) 
    : octaves_(octaves) {
    for (int octave : octaves) {
        int64_t seed = random->nextLong();
        samplers_.push_back(new PerlinNoiseSampler(seed, {octave}));
    }
}

double OctavePerlinNoiseSampler::sample(double x, double y, double z) {
    double result = 0.0;
    double amplitude = 1.0;
    double frequency = 1.0;
    
    for (PerlinNoiseSampler* sampler : samplers_) {
        result += sampler->sample(x * frequency, y * frequency, z * frequency) * amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    
    return result;
}

double OctavePerlinNoiseSampler::sample(double x, double y) {
    return sample(x, y, 0.0);
}

// ========================================
// SimplexNoiseSampler Implementation
// ========================================

SimplexNoiseSampler::SimplexNoiseSampler() {
    method_20347(0);
}

SimplexNoiseSampler::SimplexNoiseSampler(int64_t seed) {
    method_20347(seed);
}

void SimplexNoiseSampler::method_20347(int64_t seed) {
    // Initialize permutations
    permutations_.resize(256);
    for (int i = 0; i < 256; i++) {
        permutations_[i] = i;
    }
    
    // Shuffle using seed
    std::mt19937_64 rng(seed);
    for (int i = 255; i > 0; i--) {
        std::uniform_int_distribution<int> dist(0, i);
        int j = dist(rng);
        std::swap(permutations_[i], permutations_[j]);
    }
    
    // Duplicate for overflow
    permutations_.insert(permutations_.end(), permutations_.begin(), permutations_.end());
    
    field_20935.resize(256);
    for (int i = 0; i < 256; i++) {
        field_20935[i] = std::sin(i * 3.141592653589793 / 256.0 * 2.0);
    }
    
    field_20936 = 0;
    field_20937 = 0;
}

double SimplexNoiseSampler::sample2D(double x, double y) {
    return method_20348(x, y);
}

double SimplexNoiseSampler::sample3D(double x, double y, double z) {
    return method_20349(x, y, z);
}

double SimplexNoiseSampler::method_20348(double x, double y) {
    // Simplified 2D simplex noise
    double n0, n1, n2;
    const double F2 = 0.5 * (std::sqrt(3.0) - 1.0);
    const double G2 = (3.0 - std::sqrt(3.0)) / 6.0;
    
    double s = (x + y) * F2;
    int i = (int)std::floor(x + s);
    int j = (int)std::floor(y + s);
    
    double t = (i + j) * G2;
    double X0 = i - t;
    double Y0 = j - t;
    double x0 = x - X0;
    double y0 = y - Y0;
    
    int i1, j1;
    if (x0 > y0) {
        i1 = 1;
        j1 = 0;
    } else {
        i1 = 0;
        j1 = 1;
    }
    
    double x1 = x0 - i1 + G2;
    double y1 = y0 - j1 + G2;
    double x2 = x0 - 1.0 + 2.0 * G2;
    double y2 = y0 - 1.0 + 2.0 * G2;
    
    int ii = i & 255;
    int jj = j & 255;
    
    double t0 = 0.5 - x0 * x0 - y0 * y0;
    if (t0 < 0.0) {
        n0 = 0.0;
    } else {
        t0 *= t0;
        n0 = t0 * t0 * method_20350(permutations_[ii + permutations_[jj]]);
    }
    
    double t1 = 0.5 - x1 * x1 - y1 * y1;
    if (t1 < 0.0) {
        n1 = 0.0;
    } else {
        t1 *= t1;
        n1 = t1 * t1 * method_20350(permutations_[ii + i1 + permutations_[jj + j1]]);
    }
    
    double t2 = 0.5 - x2 * x2 - y2 * y2;
    if (t2 < 0.0) {
        n2 = 0.0;
    } else {
        t2 *= t2;
        n2 = t2 * t2 * method_20350(permutations_[ii + 1 + permutations_[jj + 1]]);
    }
    
    return 70.0 * (n0 + n1 + n2);
}

double SimplexNoiseSampler::method_20349(double x, double y, double z) {
    // Simplified 3D simplex noise
    // For now, return 2D noise at x,y
    return method_20348(x, y);
}

double SimplexNoiseSampler::method_20350(double d) {
    return d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
}

double SimplexNoiseSampler::method_20351(double d) {
    return d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
}

} // namespace noise
} // namespace util
