#include "nbt/Tag.h"
#include "TagReaderFns.h"
#include <stdexcept>

namespace nbt {
namespace {

// Java TagReaders.createInvalid(type)
std::shared_ptr<Tag> readInvalid(DataInput&, int, PositionTracker&) {
    throw std::runtime_error("Invalid tag id");
}

constexpr TagReader INVALID_READER{
    readInvalid, "INVALID", "UNKNOWN", false};

// Java TagReaders.VALUES — order matches tag type ids 0-12.
constexpr TagReader VALUES[] = {
    {detail::readEndTag,        "END",      "TAG_End",      true},
    {detail::readByteTag,       "BYTE",     "TAG_Byte",      true},
    {detail::readShortTag,      "SHORT",    "TAG_Short",     true},
    {detail::readIntTag,        "INT",      "TAG_Int",       true},
    {detail::readLongTag,       "LONG",     "TAG_Long",      true},
    {detail::readFloatTag,      "FLOAT",    "TAG_Float",     true},
    {detail::readDoubleTag,     "DOUBLE",   "TAG_Double",    true},
    {detail::readByteArrayTag,  "BYTE[]",   "TAG_Byte_Array", false},
    {detail::readStringTag,     "STRING",   "TAG_String",    true},
    {detail::readListTag,       "LIST",     "TAG_List",      false},
    {detail::readCompoundTag,   "COMPOUND", "TAG_Compound",  false},
    {detail::readIntArrayTag,   "INT[]",    "TAG_Int_Array", false},
    {detail::readLongArrayTag,  "LONG[]",   "TAG_Long_Array",false},
};

} // namespace

const TagReader& TagReaders::of(int type) {
    if (type < 0 || type >= static_cast<int>(std::size(VALUES))) {
        return INVALID_READER;
    }
    return VALUES[type];
}

} // namespace nbt
