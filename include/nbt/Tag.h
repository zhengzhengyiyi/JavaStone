#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nbt {

class PositionTracker;
class Tag;

/**
 * Java com.mojang.serialization equivalent of net.minecraft.nbt.TagReader:
 * knows how to read one tag's payload (without type byte / name) from a
 * DataInput, and carries the crash-report/command-feedback names used by
 * error messages.
 */
struct TagReader {
    std::shared_ptr<Tag> (*read)(class DataInput& input, int depth,
                                 PositionTracker& tracker);
    const char* crashReportName;
    const char* commandFeedbackName;
    bool immutable = false;
};

namespace TagReaders {
/** Java TagReaders.of(type); invalid ids return the INVALID reader. */
const TagReader& of(int type);
} // namespace TagReaders

/**
 * Java net.minecraft.nbt.Tag. write() serializes only the payload — the
 * parent (compound entry or NbtIo root) writes the type byte and name.
 */
class Tag {
public:
    virtual ~Tag() = default;

    virtual std::uint8_t getType() const = 0;
    virtual void write(class DataOutput& output) const = 0;
    virtual std::shared_ptr<Tag> copy() const = 0;
    virtual const TagReader& getReader() const = 0;

    /** Java Tag.asString(): StringTag returns the raw value, others toString(). */
    virtual std::string asString() const;

    /** Java-style SNBT rendering (Tag.toString()). */
    virtual std::string toString() const = 0;

    virtual bool equals(const Tag& other) const = 0;
};

} // namespace nbt
