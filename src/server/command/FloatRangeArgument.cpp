#include "server/command/FloatRangeArgument.h"

#include "server/command/CommandSyntaxException.h"
#include "server/command/StringReader.h"

#include <cerrno>
#include <cstdlib>

namespace server::command {
namespace {

// Java FloatRangeArgument.peekDigit.
bool peekDigit(StringReader& reader, bool allowFloats) {
    const char c = reader.peek();
    if ((c >= '0' && c <= '9') || c == '-') return true;
    if (allowFloats && c == '.') {
        return !reader.canRead(2) || reader.peek(1) != '.';
    }
    return false;
}

std::optional<float> parseFloat(StringReader& reader, bool allowFloats) {
    const int start = reader.getCursor();
    while (reader.canRead() && peekDigit(reader, allowFloats)) reader.skip();
    const std::string token =
        reader.getString().substr(start, reader.getCursor() - start);
    if (token.empty()) return std::nullopt;
    char* end = nullptr;
    errno = 0;
    const float value = std::strtof(token.c_str(), &end);
    if (end != token.c_str() + token.size() || errno == ERANGE) {
        throw CommandSyntaxException(
            allowFloats ? "argument.double.invalid" : "argument.int.invalid",
            reader.getRemaining(), token);
    }
    return value;
}

std::optional<float> mapFloat(std::optional<float> value,
                              const std::function<float(float)>& fn) {
    return value ? std::optional<float>(fn(*value)) : std::nullopt;
}

} // namespace

const FloatRangeArgument& FloatRangeArgument::any() {
    static const FloatRangeArgument instance{std::nullopt, std::nullopt};
    return instance;
}

FloatRangeArgument FloatRangeArgument::parse(
    StringReader& reader, bool allowFloats,
    const std::function<float(float)>& transform) {
    const auto identity = [](float v) { return v; };
    const auto& fn = transform ? transform : identity;
    if (!reader.canRead()) {
        throw CommandSyntaxException("argument.range.empty",
                                     reader.getRemaining());
    }
    const int start = reader.getCursor();
    std::optional<float> min = mapFloat(parseFloat(reader, allowFloats), fn);
    std::optional<float> max;
    if (reader.canRead(2) && reader.peek() == '.' && reader.peek(1) == '.') {
        reader.skip();
        reader.skip();
        max = mapFloat(parseFloat(reader, allowFloats), fn);
        if (!min && !max) {
            reader.setCursor(start);
            throw CommandSyntaxException("argument.range.empty",
                                         reader.getRemaining());
        }
    } else {
        if (!allowFloats && reader.canRead() && reader.peek() == '.') {
            reader.setCursor(start);
            throw CommandSyntaxException("argument.range.ints",
                                         reader.getRemaining());
        }
        max = min;
    }
    if (!min && !max) {
        reader.setCursor(start);
        throw CommandSyntaxException("argument.range.empty",
                                     reader.getRemaining());
    }
    return FloatRangeArgument(min, max);
}

} // namespace server::command
