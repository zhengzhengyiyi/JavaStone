#include "server/command/StringReader.h"

#include "server/command/CommandSyntaxException.h"

#include <cerrno>
#include <charconv>
#include <cstdlib>

namespace server::command {

void StringReader::skipWhitespace() {
    while (canRead() && peek() == ' ') skip();
}

bool StringReader::isAllowedInUnquotedString(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '_' || c == '-' || c == '.' ||
           c == '+';
}

std::string StringReader::readQuotedString() {
    const char quote = read();
    std::string result;
    bool escaped = false;
    while (canRead()) {
        const char c = read();
        if (escaped) {
            if (c == quote || c == '\\') {
                result += c;
            } else {
                setCursor(cursor_ - 1);
                throw CommandSyntaxException(
                    "argument.escape.invalid", getRemaining());
            }
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == quote) {
            return result;
        } else {
            result += c;
        }
    }
    throw CommandSyntaxException("string.unterminated.quote",
                                 getRemaining());
}

std::string StringReader::readString() {
    // Brigadier readString: a quoted string or an unquoted run of allowed
    // characters.
    if (canRead() && isQuotedStringStart(peek())) {
        return readQuotedString();
    }
    const int start = cursor_;
    while (canRead() && isAllowedInUnquotedString(peek())) skip();
    return text_.substr(start, cursor_ - start);
}

std::string StringReader::readUnquotedString() {
    const int start = cursor_;
    while (canRead() && isAllowedInUnquotedString(peek())) skip();
    return text_.substr(start, cursor_ - start);
}

std::string StringReader::readStringUntil(char terminator) {
    const int start = cursor_;
    while (canRead() && peek() != terminator) skip();
    return text_.substr(start, cursor_ - start);
}

void StringReader::expect(char c) {
    if (!canRead() || peek() != c) {
        throw CommandSyntaxException("command.expected.char",
                                     getRemaining(), std::string(1, c));
    }
    skip();
}

namespace {

template <typename T>
T parseNumber(StringReader& reader, const std::string& invalidKey) {
    const int start = reader.getCursor();
    while (reader.canRead() &&
           (StringReader::isAllowedInUnquotedString(reader.peek()) ||
            reader.peek() == '.')) {
        // Number chars overlap the unquoted set; '.' handled explicitly
        // because isAllowedInUnquotedString already includes it — kept for
        // clarity of the consumed range.
        reader.skip();
    }
    const std::string token =
        reader.getString().substr(start, reader.getCursor() - start);
    if (token.empty()) {
        throw CommandSyntaxException(invalidKey, reader.getRemaining());
    }
    T value{};
    const char* first = token.data();
    const char* last = token.data() + token.size();
    auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc() || result.ptr != last) {
        throw CommandSyntaxException(invalidKey, reader.getRemaining(), token);
    }
    return value;
}

} // namespace

int StringReader::readInt() {
    return parseNumber<int>(*this, "argument.int.invalid");
}

double StringReader::readDouble() {
    // from_chars for double is flaky on older libc++; use strtod.
    const int start = cursor_;
    while (canRead() &&
           ((peek() >= '0' && peek() <= '9') || peek() == '-' ||
            peek() == '+' || peek() == '.' || peek() == 'e' ||
            peek() == 'E')) {
        skip();
    }
    const std::string token = text_.substr(start, cursor_ - start);
    if (token.empty()) {
        throw CommandSyntaxException("argument.double.invalid",
                                     getRemaining());
    }
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(token.c_str(), &end);
    if (end != token.c_str() + token.size() || errno == ERANGE) {
        throw CommandSyntaxException("argument.double.invalid",
                                     getRemaining(), token);
    }
    return value;
}

bool StringReader::readBoolean() {
    const int start = cursor_;
    std::string token = readString();
    if (token == "true") return true;
    if (token == "false") return false;
    cursor_ = start;
    throw CommandSyntaxException("argument.bool.invalid", getRemaining());
}

} // namespace server::command
