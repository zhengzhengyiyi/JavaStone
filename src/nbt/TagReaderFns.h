#pragma once

#include "nbt/DataStreams.h"
#include "nbt/Tag.h"

namespace nbt {

class PositionTracker;

/**
 * Internal: the payload readers behind each TagReader entry (Java's
 * per-class XxxTag.READER). Defined next to their tag types; the table
 * in TagReaders.cpp wires them up.
 */
namespace detail {

std::shared_ptr<Tag> readEndTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readByteTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readShortTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readIntTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readLongTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readFloatTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readDoubleTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readByteArrayTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readStringTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readListTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readCompoundTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readIntArrayTag(DataInput& in, int depth, PositionTracker& t);
std::shared_ptr<Tag> readLongArrayTag(DataInput& in, int depth, PositionTracker& t);

} // namespace detail
} // namespace nbt
