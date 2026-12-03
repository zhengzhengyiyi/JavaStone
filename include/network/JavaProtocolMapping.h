#pragma once

namespace network::java {

// Java player-container slot <-> JavaStone unified PlayerInventory index.
// Java layout: 0 result, 1-4 crafting, 5-8 armor (head..feet), 9-35 storage,
// 36-44 hotbar, 45 off-hand.
// JavaStone unified indices: 0-8 hotbar, 9-35 storage, 36-39 armor
// (head..feet), 40 off-hand.
// The 2x2 crafting grid has no PlayerInventory backing; it uses pseudo
// indices appended after SLOT_COUNT (41): 41 = result, 42-45 = grid.
inline int javaPlayerSlotToInternal(int javaSlot) {
    if (javaSlot >= 0 && javaSlot <= 4) return 41 + javaSlot;
    if (javaSlot >= 9 && javaSlot <= 35) return javaSlot;
    if (javaSlot >= 36 && javaSlot <= 44) return javaSlot - 36;
    if (javaSlot == 45) return 40;
    if (javaSlot >= 5 && javaSlot <= 8) return javaSlot + 31;
    return -1;
}

inline int internalPlayerSlotToJava(int internalSlot) {
    if (internalSlot >= 41 && internalSlot <= 45) return internalSlot - 41;
    if (internalSlot >= 0 && internalSlot <= 8) return internalSlot + 36;
    if (internalSlot >= 9 && internalSlot <= 35) return internalSlot;
    if (internalSlot >= 36 && internalSlot <= 39) return internalSlot - 31;
    if (internalSlot == 40) return 45;
    return -1;
}

} // namespace network::java
