#pragma once

#include "nbt/Tag.h"
#include <memory>
#include <string>
#include <vector>

namespace server::command {
class StringReader;
}

namespace nbt {

class CompoundTag;
class ListTag;

/**
 * Java net.minecraft.nbt.StringNbtReader: parses SNBT text into tags.
 * Uses server::command::StringReader (Brigadier equivalent).
 */
class StringNbtReader {
public:
    explicit StringNbtReader(server::command::StringReader& reader)
        : reader_(reader) {}

    /** Java StringNbtReader.parse(String). */
    static std::shared_ptr<CompoundTag> parse(const std::string& text);

    std::shared_ptr<CompoundTag> readCompoundTag();
    std::shared_ptr<Tag> parseTag();
    std::shared_ptr<CompoundTag> parseCompoundTag();

private:
    std::string readKeyString();
    std::shared_ptr<Tag> parseTagPrimitive();
    std::shared_ptr<Tag> parsePrimitive(const std::string& input);
    std::shared_ptr<Tag> parseTagArray();
    std::shared_ptr<Tag> parseListTag();
    std::shared_ptr<Tag> parseTagPrimitiveArray();
    /** Java readArray: validates element reader identity, returns tags. */
    std::vector<std::shared_ptr<Tag>> readArray(
        const TagReader& elementReader, const char* arrayFeedbackName);
    bool readComma();
    void expect(char c);

    server::command::StringReader& reader_;
};

} // namespace nbt
