#pragma once

#include <functional>

namespace util {

/**
 * BooleanBiFunction represents a boolean function that takes two arguments.
 */
using BooleanBiFunction = std::function<bool(bool, bool)>;

// Common boolean bi-functions
namespace BooleanBiFunctions {
    inline bool AND(bool a, bool b) { return a && b; }
    inline bool OR(bool a, bool b) { return a || b; }
    inline bool XOR(bool a, bool b) { return a != b; }
    inline bool NAND(bool a, bool b) { return !(a && b); }
    inline bool NOR(bool a, bool b) { return !(a || b); }
    inline bool XNOR(bool a, bool b) { return a == b; }
}

} // namespace util
