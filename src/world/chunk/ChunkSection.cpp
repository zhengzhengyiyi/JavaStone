#include "world/chunk/ChunkSection.h"

namespace world {
namespace chunk {

ChunkSection::ChunkSection(int yOffset)
    : ChunkSection(yOffset, 0, 0, 0) {
}

ChunkSection::ChunkSection(int yOffset, std::int16_t nonEmptyBlockCount,
                           std::int16_t randomTickableBlockCount, std::int16_t nonEmptyFluidCount)
    : yOffset_(yOffset)
    , nonEmptyBlockCount_(nonEmptyBlockCount)
    , randomTickableBlockCount_(randomTickableBlockCount)
    , nonEmptyFluidCount_(nonEmptyFluidCount) {
    // container_ = new PalettedContainer<BlockState>(palette, Block::STATE_IDS, NbtHelper::toBlockState, NbtHelper::fromBlockState, Blocks::AIR.getDefaultState());
}

BlockState* ChunkSection::getBlockState(int x, int y, int z) {
    // return container_->get(x, y, z);
    return nullptr; // Placeholder
}

FluidState* ChunkSection::getFluidState(int x, int y, int z) {
    // return container_->get(x, y, z)->getFluidState();
    return nullptr; // Placeholder
}

void ChunkSection::lock() {
    // container_->lock();
}

void ChunkSection::unlock() {
    // container_->unlock();
}

BlockState* ChunkSection::setBlockState(int x, int y, int z, BlockState* state) {
    return setBlockState(x, y, z, state, true);
}

BlockState* ChunkSection::setBlockState(int x, int y, int z, BlockState* state, bool lock) {
    // BlockState* blockState = lock ? container_->setSync(x, y, z, state) : container_->set(x, y, z, state);
    // FluidState* fluidState = blockState->getFluidState();
    // FluidState* fluidState2 = state->getFluidState();
    // if (!blockState->isAir()) {
    //     nonEmptyBlockCount_ = (std::int16_t)(nonEmptyBlockCount_ - 1);
    //     if (blockState->hasRandomTicks()) {
    //         randomTickableBlockCount_ = (std::int16_t)(randomTickableBlockCount_ - 1);
    //     }
    // }
    // if (!fluidState->isEmpty()) {
    //     nonEmptyFluidCount_ = (std::int16_t)(nonEmptyFluidCount_ - 1);
    // }
    // if (!state->isAir()) {
    //     nonEmptyBlockCount_ = (std::int16_t)(nonEmptyBlockCount_ + 1);
    //     if (state->hasRandomTicks()) {
    //         randomTickableBlockCount_ = (std::int16_t)(randomTickableBlockCount_ + 1);
    //     }
    // }
    // if (!fluidState2->isEmpty()) {
    //     nonEmptyFluidCount_ = (std::int16_t)(nonEmptyFluidCount_ + 1);
    // }
    // return blockState;
    return nullptr; // Placeholder
}

bool ChunkSection::isEmpty() {
    return nonEmptyBlockCount_ == 0;
}

bool ChunkSection::isEmpty(ChunkSection* section) {
    // return section == WorldChunk::EMPTY_SECTION || section->isEmpty();
    return section == nullptr || section->isEmpty();
}

bool ChunkSection::hasRandomTicks() {
    return hasRandomBlockTicks() || hasRandomFluidTicks();
}

bool ChunkSection::hasRandomBlockTicks() {
    return randomTickableBlockCount_ > 0;
}

bool ChunkSection::hasRandomFluidTicks() {
    return nonEmptyFluidCount_ > 0;
}

int ChunkSection::getYOffset() {
    return yOffset_;
}

void ChunkSection::calculateCounts() {
    nonEmptyBlockCount_ = 0;
    randomTickableBlockCount_ = 0;
    nonEmptyFluidCount_ = 0;
    // container_->method_21732((blockState, i) -> {
    //     FluidState* fluidState = blockState->getFluidState();
    //     if (!blockState->isAir()) {
    //         nonEmptyBlockCount_ = (std::int16_t)(nonEmptyBlockCount_ + i);
    //         if (blockState->hasRandomTicks()) {
    //             randomTickableBlockCount_ = (std::int16_t)(randomTickableBlockCount_ + i);
    //         }
    //     }
    //     if (!fluidState->isEmpty()) {
    //         nonEmptyBlockCount_ = (std::int16_t)(nonEmptyBlockCount_ + i);
    //         if (fluidState->hasRandomTicks()) {
    //             nonEmptyFluidCount_ = (std::int16_t)(nonEmptyFluidCount_ + i);
    //         }
    //     }
    // });
}

// PalettedContainer<BlockState>* ChunkSection::getContainer() {
//     return container_;
// }

void ChunkSection::fromPacket(PacketByteBuf* packetByteBuf) {
    // nonEmptyBlockCount_ = packetByteBuf->readShort();
    // container_->fromPacket(packetByteBuf);
}

void ChunkSection::toPacket(PacketByteBuf* packetByteBuf) {
    // packetByteBuf->writeShort(nonEmptyBlockCount_);
    // container_->toPacket(packetByteBuf);
}

int ChunkSection::getPacketSize() {
    // return 2 + container_->getPacketSize();
    return 2; // Placeholder
}

bool ChunkSection::method_19523(BlockState* blockState) {
    // return container_->method_19526(blockState);
    return false; // Placeholder
}

} // namespace chunk
} // namespace world
