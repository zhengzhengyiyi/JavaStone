#pragma once

#include <string>

namespace world {

/**
 * Dimension identifies which world layer a position/entity lives in.
 * Mirrors Java's dimension registry keys ("minecraft:overworld",
 * "minecraft:the_nether", "minecraft:the_end"). The End is reserved for
 * later; only Overworld and Nether are simulated today.
 */
enum class Dimension {
    Overworld = 0,
    Nether = 1,
    End = 2
};

// Java dimension ids used inside player NBT (0=overworld, -1=nether, 1=end).
inline int dimensionNbtId(Dimension dimension) {
    switch (dimension) {
        case Dimension::Nether: return -1;
        case Dimension::End: return 1;
        default: return 0;
    }
}

inline Dimension dimensionFromNbtId(int id) {
    if (id == -1) return Dimension::Nether;
    if (id == 1) return Dimension::End;
    return Dimension::Overworld;
}

inline const char* dimensionName(Dimension dimension) {
    switch (dimension) {
        case Dimension::Nether: return "minecraft:the_nether";
        case Dimension::End: return "minecraft:the_end";
        default: return "minecraft:overworld";
    }
}

inline Dimension dimensionFromName(const std::string& name) {
    if (name == "minecraft:the_nether" || name == "the_nether") return Dimension::Nether;
    if (name == "minecraft:the_end" || name == "the_end") return Dimension::End;
    return Dimension::Overworld;
}

// Java's portal coordinate scaling: the Nether is 1/8 the size of the
// Overworld on both horizontal axes.
inline double coordinateScale(Dimension dimension) {
    return dimension == Dimension::Nether ? 0.125 : 1.0;
}

inline Dimension otherDimension(Dimension dimension) {
    if (dimension == Dimension::Nether) return Dimension::Overworld;
    if (dimension == Dimension::Overworld) return Dimension::Nether;
    return dimension; // End has no portal counterpart yet
}

} // namespace world
