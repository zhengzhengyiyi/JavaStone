#include "util/text/JsonValue.h"

#include <cctype>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace Texts {
namespace {

void appendUtf8(std::string& output, unsigned int codePoint) {
    if (codePoint <= 0x7f) {
        output.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7ff) {
        output.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else if (codePoint <= 0xffff) {
        output.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else {
        output.push_back(static_cast<char>(0xf0 | (codePoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    }
}

void appendEscaped(std::string& output, const std::string& value) {
    output.push_back('"');
    for (const unsigned char character : value) {
        switch (character) {
        case '"': output += "\\\""; break;
        case '\\': output += "\\\\"; break;
        case '\b': output += "\\b"; break;
        case '\f': output += "\\f"; break;
        case '\n': output += "\\n"; break;
        case '\r': output += "\\r"; break;
        case '\t': output += "\\t"; break;
        default:
            if (character < 0x20) {
                std::ostringstream escaped;
                escaped << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(character);
                output += escaped.str();
            } else {
                output.push_back(static_cast<char>(character));
            }
        }
    }
    output.push_back('"');
}

void appendJson(std::string& output, const JsonValue& value) {
    if (value.isNull()) {
        output += "null";
    } else if (value.isBool()) {
        output += value.asBool() ? "true" : "false";
    } else if (value.isNumber()) {
        std::ostringstream number;
        number << std::setprecision(17) << value.asNumber();
        output += number.str();
    } else if (value.isString()) {
        appendEscaped(output, value.asString());
    } else if (value.isArray()) {
        output.push_back('[');
        bool first = true;
        for (const auto& item : value.asArray()) {
            if (!first) output.push_back(',');
            appendJson(output, item);
            first = false;
        }
        output.push_back(']');
    } else {
        output.push_back('{');
        bool first = true;
        for (const auto& entry : value.asObject()) {
            if (!first) output.push_back(',');
            appendEscaped(output, entry.first);
            output.push_back(':');
            appendJson(output, entry.second);
            first = false;
        }
        output.push_back('}');
    }
}

class JsonParser {
public:
    explicit JsonParser(const std::string& input) : input_(input) {}

    JsonValue parse() {
        skipWhitespace();
        JsonValue value = parseValue();
        skipWhitespace();
        if (position_ != input_.size()) fail("Unexpected trailing input");
        return value;
    }

private:
    JsonValue parseValue() {
        skipWhitespace();
        if (position_ >= input_.size()) fail("Unexpected end of input");
        switch (input_[position_]) {
        case 'n': expect("null"); return nullptr;
        case 't': expect("true"); return true;
        case 'f': expect("false"); return false;
        case '"': return parseString();
        case '[': return parseArray();
        case '{': return parseObject();
        default: return parseNumber();
        }
    }

    JsonValue parseArray() {
        ++position_;
        JsonValue::Array result;
        skipWhitespace();
        if (consume(']')) return result;
        do {
            result.push_back(parseValue());
            skipWhitespace();
            if (consume(']')) return result;
            if (!consume(',')) fail("Expected ',' in array");
        } while (true);
    }

    JsonValue parseObject() {
        ++position_;
        JsonValue::Object result;
        skipWhitespace();
        if (consume('}')) return result;
        do {
            skipWhitespace();
            if (position_ >= input_.size() || input_[position_] != '"') fail("Expected object key");
            std::string key = parseString();
            skipWhitespace();
            if (!consume(':')) fail("Expected ':' after object key");
            result[std::move(key)] = parseValue();
            skipWhitespace();
            if (consume('}')) return result;
            if (!consume(',')) fail("Expected ',' in object");
        } while (true);
    }

    std::string parseString() {
        ++position_;
        std::string result;
        while (position_ < input_.size()) {
            const unsigned char character = static_cast<unsigned char>(input_[position_++]);
            if (character == '"') return result;
            if (character < 0x20) fail("Control character in string");
            if (character != '\\') {
                result.push_back(static_cast<char>(character));
                continue;
            }
            if (position_ >= input_.size()) fail("Incomplete escape sequence");
            switch (input_[position_++]) {
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'b': result.push_back('\b'); break;
            case 'f': result.push_back('\f'); break;
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case 'u': appendUtf8(result, parseHexCodePoint()); break;
            default: fail("Invalid escape sequence");
            }
        }
        fail("Unterminated string");
    }

    unsigned int parseHexCodePoint() {
        unsigned int result = readHexQuad();
        if (result >= 0xd800 && result <= 0xdbff && position_ + 2 <= input_.size() &&
            input_[position_] == '\\' && input_[position_ + 1] == 'u') {
            position_ += 2;
            const unsigned int low = readHexQuad();
            if (low >= 0xdc00 && low <= 0xdfff) {
                result = 0x10000 + ((result - 0xd800) << 10) + (low - 0xdc00);
            }
        }
        return result;
    }

    unsigned int readHexQuad() {
        if (position_ + 4 > input_.size()) fail("Incomplete unicode escape");
        unsigned int result = 0;
        for (int index = 0; index < 4; ++index) {
            const char digit = input_[position_++];
            result <<= 4;
            if (digit >= '0' && digit <= '9') result |= static_cast<unsigned int>(digit - '0');
            else if (digit >= 'a' && digit <= 'f') result |= static_cast<unsigned int>(digit - 'a' + 10);
            else if (digit >= 'A' && digit <= 'F') result |= static_cast<unsigned int>(digit - 'A' + 10);
            else fail("Invalid unicode escape");
        }
        return result;
    }

    JsonValue parseNumber() {
        const std::size_t start = position_;
        consume('-');
        if (!consume('0')) {
            if (position_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[position_]))) {
                fail("Invalid number");
            }
            while (position_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[position_]))) ++position_;
        }
        if (consume('.')) {
            if (position_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[position_]))) fail("Invalid fraction");
            while (position_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[position_]))) ++position_;
        }
        if (position_ < input_.size() && (input_[position_] == 'e' || input_[position_] == 'E')) {
            ++position_;
            if (position_ < input_.size() && (input_[position_] == '+' || input_[position_] == '-')) ++position_;
            if (position_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[position_]))) fail("Invalid exponent");
            while (position_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[position_]))) ++position_;
        }
        try {
            return std::stod(input_.substr(start, position_ - start));
        } catch (const std::exception&) {
            fail("Invalid number");
        }
    }

    void expect(const char* token) {
        while (*token) {
            if (position_ >= input_.size() || input_[position_++] != *token++) fail("Invalid token");
        }
    }

    void skipWhitespace() {
        while (position_ < input_.size() && (input_[position_] == ' ' || input_[position_] == '\n' ||
               input_[position_] == '\r' || input_[position_] == '\t')) ++position_;
    }

    bool consume(char character) {
        if (position_ < input_.size() && input_[position_] == character) {
            ++position_;
            return true;
        }
        return false;
    }

    [[noreturn]] void fail(const char* message) const {
        throw std::invalid_argument(std::string(message) + " at byte " + std::to_string(position_));
    }

    const std::string& input_;
    std::size_t position_ = 0;
};

}

JsonValue::JsonValue() : value_(nullptr) {}
JsonValue::JsonValue(std::nullptr_t) : value_(nullptr) {}
JsonValue::JsonValue(bool value) : value_(value) {}
JsonValue::JsonValue(int value) : value_(static_cast<double>(value)) {}
JsonValue::JsonValue(double value) : value_(value) {}
JsonValue::JsonValue(const char* value) : value_(std::string(value)) {}
JsonValue::JsonValue(std::string value) : value_(std::move(value)) {}
JsonValue::JsonValue(Array value) : value_(std::move(value)) {}
JsonValue::JsonValue(Object value) : value_(std::move(value)) {}

bool JsonValue::isNull() const { return std::holds_alternative<std::nullptr_t>(value_); }
bool JsonValue::isBool() const { return std::holds_alternative<bool>(value_); }
bool JsonValue::isNumber() const { return std::holds_alternative<double>(value_); }
bool JsonValue::isString() const { return std::holds_alternative<std::string>(value_); }
bool JsonValue::isArray() const { return std::holds_alternative<Array>(value_); }
bool JsonValue::isObject() const { return std::holds_alternative<Object>(value_); }
bool JsonValue::asBool() const { return std::get<bool>(value_); }
double JsonValue::asNumber() const { return std::get<double>(value_); }
const std::string& JsonValue::asString() const { return std::get<std::string>(value_); }
const JsonValue::Array& JsonValue::asArray() const { return std::get<Array>(value_); }
JsonValue::Array& JsonValue::asArray() { return std::get<Array>(value_); }
const JsonValue::Object& JsonValue::asObject() const { return std::get<Object>(value_); }
JsonValue::Object& JsonValue::asObject() { return std::get<Object>(value_); }
bool JsonValue::contains(const std::string& key) const { return isObject() && asObject().find(key) != asObject().end(); }
const JsonValue& JsonValue::at(const std::string& key) const { return asObject().at(key); }
JsonValue& JsonValue::operator[](const std::string& key) { return asObject()[key]; }
const JsonValue::Storage& JsonValue::storage() const { return value_; }

std::string JsonValue::dump() const {
    std::string result;
    appendJson(result, *this);
    return result;
}

JsonValue JsonValue::parse(const std::string& json) {
    return JsonParser(json).parse();
}

}