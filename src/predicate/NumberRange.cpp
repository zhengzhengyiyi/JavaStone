#include "predicate/NumberRange.h"

#include "server/command/CommandSyntaxException.h"
#include "server/command/StringReader.h"

#include <cerrno>
#include <cstdlib>

namespace predicate {
namespace {

// Java NumberRange.isNextCharValid: digits/'-' always; '.' only when not
// the first dot of a '..' separator.
bool isNextCharValid(server::command::StringReader& reader) {
    const char c = reader.peek();
    if ((c >= '0' && c <= '9') || c == '-') return true;
    if (c == '.') {
        return !reader.canRead(2) || reader.peek(1) != '.';
    }
    return false;
}

// Java NumberRange.fromStringReader: consume the numeric token, null when
// empty, throw the invalid-number exception on parse failure.
template <typename T>
std::optional<T> fromStringReader(
    server::command::StringReader& reader,
    const std::function<T(const std::string&)>& converter,
    const std::string& invalidKey) {
    const int start = reader.getCursor();
    while (reader.canRead() && isNextCharValid(reader)) reader.skip();
    const std::string token =
        reader.getString().substr(start, reader.getCursor() - start);
    if (token.empty()) return std::nullopt;
    try {
        return converter(token);
    } catch (...) {
        throw server::command::CommandSyntaxException(invalidKey,
            reader.getRemaining(), token);
    }
}

template <typename T, typename Range, typename Factory>
Range parseRange(server::command::StringReader& reader, Factory&& factory,
                 const std::function<T(const std::string&)>& converter,
                 const std::string& invalidKey,
                 const std::function<T(T)>& mapper) {
    if (!reader.canRead()) {
        throw server::command::CommandSyntaxException("argument.range.empty",
                                                      reader.getRemaining());
    }
    const int start = reader.getCursor();
    try {
        std::optional<T> min = fromStringReader<T>(reader, converter, invalidKey);
        if (min) min = mapper(*min);
        std::optional<T> max;
        if (reader.canRead(2) && reader.peek() == '.' && reader.peek(1) == '.') {
            reader.skip();
            reader.skip();
            max = fromStringReader<T>(reader, converter, invalidKey);
            if (max) max = mapper(*max);
            if (!min && !max) {
                throw server::command::CommandSyntaxException(
                    "argument.range.empty", reader.getRemaining());
            }
        } else {
            max = min;
        }
        if (!min && !max) {
            throw server::command::CommandSyntaxException(
                "argument.range.empty", reader.getRemaining());
        }
        return factory(min, max);
    } catch (server::command::CommandSyntaxException& e) {
        reader.setCursor(start);
        throw;
    }
}

} // namespace

const IntRange& IntRange::any() {
    static const IntRange instance;
    return instance;
}

IntRange IntRange::parse(
    server::command::StringReader& reader,
    const std::function<std::int32_t(std::int32_t)>& converter) {
    const auto identity = [](std::int32_t v) { return v; };
    const auto& fn = converter ? converter : identity;
    return parseRange<std::int32_t, IntRange>(
        reader,
        [](std::optional<std::int32_t> min, std::optional<std::int32_t> max) {
            if (min && max && *min > *max) {
                throw server::command::CommandSyntaxException(
                    "argument.range.swapped");
            }
            return IntRange(min, max);
        },
        [](const std::string& token) -> std::int32_t {
            char* end = nullptr;
            errno = 0;
            const long v = std::strtol(token.c_str(), &end, 10);
            if (end != token.c_str() + token.size() || errno == ERANGE) {
                throw;
            }
            return static_cast<std::int32_t>(v);
        },
        "argument.int.invalid",
        fn);
}

const FloatRange& FloatRange::any() {
    static const FloatRange instance;
    return instance;
}

FloatRange FloatRange::parse(
    server::command::StringReader& reader,
    const std::function<float(float)>& mapper) {
    const auto identity = [](float v) { return v; };
    const auto& fn = mapper ? mapper : identity;
    return parseRange<float, FloatRange>(
        reader,
        [](std::optional<float> min, std::optional<float> max) {
            if (min && max && *min > *max) {
                throw server::command::CommandSyntaxException(
                    "argument.range.swapped");
            }
            return FloatRange(min, max);
        },
        [](const std::string& token) -> float {
            char* end = nullptr;
            errno = 0;
            const double v = std::strtod(token.c_str(), &end);
            if (end != token.c_str() + token.size() || errno == ERANGE) {
                throw;
            }
            return static_cast<float>(v);
        },
        "argument.float.invalid",
        fn);
}

} // namespace predicate
