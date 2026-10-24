#pragma once

#include <cstdint>
#include <vector>
#include "util/Random.h"

namespace util {
namespace noise {

/**
 * PerlinNoiseSampler implements Perlin noise for terrain generation.
 * This mirrors the Java PerlinNoiseSampler class from Minecraft.
 */
class PerlinNoiseSampler {
public:
    PerlinNoiseSampler(const std::vector<int>& octaves);
    PerlinNoiseSampler(int64_t seed, const std::vector<int>& octaves);

    double sample(double x, double y, double z);
    double sample(double x, double y);
    void method_20334(double x, double y, double z, double* d, double e);
    void method_20335(double x, double y, double z, double* d, double e);

private:
    static const int field_35832 = 256;
    std::vector<int> permutations_;
    std::vector<double> field_35834;
    int field_35835;
    int field_35836;

    double sample(double x, double y, double z, double d, double e);
    double method_20337(double x, double y, double z, double d, double e);
    static double method_20338(double d);
    static double method_20339(double d);
    static double method_20340(double d);
    static double method_20341(double d);
};

/**
 * OctavePerlinNoiseSampler combines multiple Perlin noise octaves.
 * This mirrors the Java OctavePerlinNoiseSampler class from Minecraft.
 */
class OctavePerlinNoiseSampler {
public:
    OctavePerlinNoiseSampler(Random* random, const std::vector<int>& octaves);

    double sample(double x, double y, double z);
    double sample(double x, double y);

private:
    std::vector<PerlinNoiseSampler*> samplers_;
    std::vector<int> octaves_;
};

/**
 * SimplexNoiseSampler implements Simplex noise for terrain generation.
 * This mirrors the Java SimplexNoiseSampler class from Minecraft.
 */
class SimplexNoiseSampler {
public:
    SimplexNoiseSampler();
    SimplexNoiseSampler(int64_t seed);

    double sample2D(double x, double y);
    double sample3D(double x, double y, double z);

private:
    static const int field_20931 = 256;
    std::vector<int> permutations_;
    std::vector<double> field_20935;
    int field_20936;
    int field_20937;

    void method_20347(int64_t seed);
    double method_20348(double x, double y);
    double method_20349(double x, double y, double z);
    static double method_20350(double d);
    static double method_20351(double d);
};

} // namespace noise
} // namespace util
