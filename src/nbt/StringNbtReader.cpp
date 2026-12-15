#include "nbt/StringNbtReader.h"
#include "nbt/ArrayTags.h"
#include "nbt/CompoundTag.h"
#include "nbt/ListTag.h"
#include "nbt/Tags.h"
#include "server/command/CommandSyntaxException.h"
#include "server/command/StringReader.h"
#include <cctype>
#include <regex>

namespace nbt {
namespace {

using server::command::CommandSyntaxException;
using server::command::StringReader;

CommandSyntaxException snbtError(const char* key, StringReader& reader,
                                 std::string arg = {},
                                 std::string arg2 = {}) {
    return CommandSyntaxException(key, reader.getRemaining(),
                                  std::move(arg), std::move(arg2));
}

const std::regex& doubleImplicitPattern() {
    static const std::regex p(
        "[-+]?(?:[0-9]+[.]|[0-9]*[.][0-9]+)(?:e[-+]?[0-9]+)?",
        std::regex_constants::icase);
    return p;
}
const std::regex& doublePattern() {
    static const std::regex p(
        "[-+]?(?:[0-9]+[.]?|[0-9]*[.][0-9]+)(?:e[-+]?[0-9]+)?d",
        std::regex_constants::icase);
    return p;
}
const std::regex& floatPattern() {
    static const std::regex p(
        "[-+]?(?:[0-9]+[.]?|[0-9]*[.][0-9]+)(?:e[-+]?[0-9]+)?f",
        std::regex_constants::icase);
    return p;
}
const std::regex& bytePattern() {
    static const std::regex p("[-+]?(?:0|[1-9][0-9]*)b",
                              std::regex_constants::icase);
    return p;
}
const std::regex& longPattern() {
    static const std::regex p("[-+]?(?:0|[1-9][0-9]*)l",
                              std::regex_constants::icase);
    return p;
}
const std::regex& shortPattern() {
    static const std::regex p("[-+]?(?:0|[1-9][0-9]*)s",
                              std::regex_constants::icase);
    return p;
}
const std::regex& intPattern() {
    static const std::regex p("[-+]?(?:0|[1-9][0-9]*)");
    return p;
}

std::int64_t parseLongStrict(const std::string& s) {
    std::size_t pos = 0;
    const long long v = std::stoll(s, &pos);
    if (pos != s.size()) throw std::invalid_argument("trailing");
    return v;
}

} // namespace

std::shared_ptr<CompoundTag> StringNbtReader::parse(const std::string& text) {
    StringReader reader(text);
    return StringNbtReader(reader).readCompoundTag();
}

std::shared_ptr<CompoundTag> StringNbtReader::readCompoundTag() {
    auto tag = parseCompoundTag();
    reader_.skipWhitespace();
    if (reader_.canRead()) {
        throw snbtError("argument.nbt.trailing", reader_);
    }
    return tag;
}

std::string StringNbtReader::readKeyString() {
    reader_.skipWhitespace();
    if (!reader_.canRead()) {
        throw snbtError("argument.nbt.expected.key", reader_);
    }
    return reader_.readString();
}

std::shared_ptr<Tag> StringNbtReader::parseTagPrimitive() {
    reader_.skipWhitespace();
    const int start = reader_.getCursor();
    if (StringReader::isQuotedStringStart(reader_.peek())) {
        return StringTag::of(reader_.readQuotedString());
    }
    const std::string token = reader_.readUnquotedString();
    if (token.empty()) {
        reader_.setCursor(start);
        throw snbtError("argument.nbt.expected.value", reader_);
    }
    return parsePrimitive(token);
}

std::shared_ptr<Tag> StringNbtReader::parsePrimitive(const std::string& input) {
    try {
        if (std::regex_match(input, floatPattern())) {
            return FloatTag::of(std::stof(input.substr(0, input.size() - 1)));
        }
        if (std::regex_match(input, bytePattern())) {
            const long v =
                std::stol(input.substr(0, input.size() - 1));
            if (v < -128 || v > 127) throw std::out_of_range("byte");
            return ByteTag::of(static_cast<std::int8_t>(v));
        }
        if (std::regex_match(input, longPattern())) {
            return LongTag::of(parseLongStrict(
                input.substr(0, input.size() - 1)));
        }
        if (std::regex_match(input, shortPattern())) {
            const long v =
                std::stol(input.substr(0, input.size() - 1));
            if (v < -32768 || v > 32767) throw std::out_of_range("short");
            return ShortTag::of(static_cast<std::int16_t>(v));
        }
        if (std::regex_match(input, intPattern())) {
            const long v = std::stol(input);
            if (v < INT32_MIN || v > INT32_MAX) {
                throw std::out_of_range("int");
            }
            return IntTag::of(static_cast<std::int32_t>(v));
        }
        if (std::regex_match(input, doublePattern())) {
            return DoubleTag::of(std::stod(
                input.substr(0, input.size() - 1)));
        }
        if (std::regex_match(input, doubleImplicitPattern())) {
            return DoubleTag::of(std::stod(input));
        }
        {
            // Java "true".equalsIgnoreCase(input) / "false".
            std::string lower = input;
            for (char& c : lower) c = static_cast<char>(
                std::tolower(static_cast<unsigned char>(c)));
            if (lower == "true") return ByteTag::of(true);
            if (lower == "false") return ByteTag::of(false);
        }
    } catch (const std::exception&) {
        // Java catches NumberFormatException → falls through to StringTag.
    }
    return StringTag::of(input);
}

std::shared_ptr<Tag> StringNbtReader::parseTag() {
    reader_.skipWhitespace();
    if (!reader_.canRead()) {
        throw snbtError("argument.nbt.expected.value", reader_);
    }
    const char c = reader_.peek();
    if (c == '{') return parseCompoundTag();
    if (c == '[') return parseTagArray();
    return parseTagPrimitive();
}

std::shared_ptr<Tag> StringNbtReader::parseTagArray() {
    // Java: [B;...] / [I;...] / [L;...] primitive arrays when the char
    // after '[' is unquoted and the one after that is ';'.
    if (reader_.canRead(3) &&
        !StringReader::isQuotedStringStart(reader_.peek(1)) &&
        reader_.peek(2) == ';') {
        return parseTagPrimitiveArray();
    }
    return parseListTag();
}

std::shared_ptr<CompoundTag> StringNbtReader::parseCompoundTag() {
    expect('{');
    auto compound = std::make_shared<CompoundTag>();
    reader_.skipWhitespace();
    while (reader_.canRead() && reader_.peek() != '}') {
        const int start = reader_.getCursor();
        const std::string key = readKeyString();
        if (key.empty()) {
            reader_.setCursor(start);
            throw snbtError("argument.nbt.expected.key", reader_);
        }
        expect(':');
        compound->put(key, parseTag());
        if (!readComma()) break;
        if (reader_.canRead()) continue;
        throw snbtError("argument.nbt.expected.key", reader_);
    }
    expect('}');
    return compound;
}

std::shared_ptr<Tag> StringNbtReader::parseListTag() {
    expect('[');
    reader_.skipWhitespace();
    if (!reader_.canRead()) {
        throw snbtError("argument.nbt.expected.value", reader_);
    }
    auto list = std::make_shared<ListTag>();
    const TagReader* elementReader = nullptr;
    while (reader_.peek() != ']') {
        const int start = reader_.getCursor();
        auto tag = parseTag();
        const TagReader& tagReader = tag->getReader();
        if (!elementReader) {
            elementReader = &tagReader;
        } else if (&tagReader != elementReader) {
            reader_.setCursor(start);
            throw snbtError("argument.nbt.list.mixed", reader_,
                            tagReader.commandFeedbackName,
                            elementReader->commandFeedbackName);
        }
        list->add(std::move(tag));
        if (!readComma()) break;
        if (reader_.canRead()) continue;
        throw snbtError("argument.nbt.expected.value", reader_);
    }
    expect(']');
    return list;
}

std::shared_ptr<Tag> StringNbtReader::parseTagPrimitiveArray() {
    expect('[');
    const int start = reader_.getCursor();
    const char typeChar = reader_.read();
    reader_.read();  // ';'
    reader_.skipWhitespace();
    if (!reader_.canRead()) {
        throw snbtError("argument.nbt.expected.value", reader_);
    }
    if (typeChar == 'B' || typeChar == 'L' || typeChar == 'I') {
        const TagReader& elementReader =
            typeChar == 'B' ? TagReaders::of(1)
            : typeChar == 'L' ? TagReaders::of(4)
                              : TagReaders::of(3);
        const char* arrayName =
            typeChar == 'B' ? "TAG_Byte_Array"
            : typeChar == 'L' ? "TAG_Long_Array"
                              : "TAG_Int_Array";
        auto numbers = readArray(elementReader, arrayName);
        if (typeChar == 'B') {
            std::vector<std::int8_t> values;
            for (const auto& tag : numbers) {
                values.push_back(
                    dynamic_cast<const AbstractNumberTag*>(tag.get())
                        ->getByte());
            }
            return ByteArrayTag::of(std::move(values));
        }
        if (typeChar == 'L') {
            std::vector<std::int64_t> values;
            for (const auto& tag : numbers) {
                values.push_back(
                    dynamic_cast<const AbstractNumberTag*>(tag.get())
                        ->getLong());
            }
            return LongArrayTag::of(std::move(values));
        }
        std::vector<std::int32_t> values;
        for (const auto& tag : numbers) {
            values.push_back(
                dynamic_cast<const AbstractNumberTag*>(tag.get())->getInt());
        }
        return IntArrayTag::of(std::move(values));
    }
    reader_.setCursor(start);
    throw snbtError("argument.nbt.array.invalid", reader_,
                    std::string(1, typeChar));
}

std::vector<std::shared_ptr<Tag>> StringNbtReader::readArray(
    const TagReader& elementReader, const char* arrayFeedbackName) {
    std::vector<std::shared_ptr<Tag>> values;
    while (reader_.peek() != ']') {
        const int start = reader_.getCursor();
        auto tag = parseTag();
        const TagReader& tagReader = tag->getReader();
        if (&tagReader != &elementReader) {
            reader_.setCursor(start);
            throw snbtError("argument.nbt.array.mixed", reader_,
                            tagReader.commandFeedbackName, arrayFeedbackName);
        }
        values.push_back(std::move(tag));
        if (!readComma()) break;
        if (reader_.canRead()) continue;
        throw snbtError("argument.nbt.expected.value", reader_);
    }
    expect(']');
    return values;
}

bool StringNbtReader::readComma() {
    reader_.skipWhitespace();
    if (reader_.canRead() && reader_.peek() == ',') {
        reader_.skip();
        reader_.skipWhitespace();
        return true;
    }
    return false;
}

void StringNbtReader::expect(char c) {
    reader_.skipWhitespace();
    reader_.expect(c);
}

} // namespace nbt
