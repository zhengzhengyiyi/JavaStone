#pragma once

#include <cstdint>

// Forward declarations
class BlockState;
class FluidState;
template<typename T> class PalettedContainer;
class PacketByteBuf;

namespace world {
namespace chunk {

/**
 * ChunkSection represents a 16x16x16 section of a chunk.
 * This mirrors the Java ChunkSection class from Minecraft.
 */
class ChunkSection {
public:
    static const int SIZE = 16;
    static const int BLOCK_COUNT = SIZE * SIZE * SIZE;

    ChunkSection(int yOffset);
    ChunkSection(int yOffset, std::int16_t nonEmptyBlockCount,
                std::int16_t randomTickableBlockCount, std::int16_t nonEmptyFluidCount);

    BlockState* getBlockState(int x, int y, int z);
    FluidState* getFluidState(int x, int y, int z);

    void lock();
    void unlock();

    BlockState* setBlockState(int x, int y, int z, BlockState* state);
    BlockState* setBlockState(int x, int y, int z, BlockState* state, bool lock);

    bool isEmpty();
    static bool isEmpty(ChunkSection* section);

    bool hasRandomTicks();
    bool hasRandomBlockTicks();
    bool hasRandomFluidTicks();

    int getYOffset();

    void calculateCounts();

    // PalettedContainer<BlockState>* getContainer(); // Commented out - PalettedContainer not implemented

    void fromPacket(PacketByteBuf* packetByteBuf);
    void toPacket(PacketByteBuf* packetByteBuf);

    int getPacketSize();

    bool method_19523(BlockState* blockState);

private:
    int yOffset_;
    std::int16_t nonEmptyBlockCount_;
    std::int16_t randomTickableBlockCount_;
    std::int16_t nonEmptyFluidCount_;
    // PalettedContainer<BlockState>* container_; // Commented out - PalettedContainer not implemented
};

} // namespace chunk
} // namespace world
