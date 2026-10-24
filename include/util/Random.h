#pragma once

#include <cstdint>

/**
 * Random is a placeholder for Java's Random class.
 * This is a minimal implementation to allow compilation.
 */
class Random {
public:
    Random();
    Random(int seed);
    Random(int64_t seed);
    
    void setSeed(int64_t seed);
    int nextInt();
    int nextInt(int bound);
    float nextFloat();
    double nextDouble();
    int64_t nextLong();
    bool nextBoolean();
    int next(int bits);
    
protected:
    int64_t seed_;
};
