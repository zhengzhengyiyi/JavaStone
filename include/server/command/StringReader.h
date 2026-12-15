#pragma once

#include <string>

namespace server::command {

/**
 * Cursor over a command argument string. Mirrors the subset of
 * com.mojang.brigadier.StringReader used by the entity-selector parser:
 * peek/skip/canRead, whitespace skipping, string/unquoted/delimited reads,
 * and typed reads (int/double/boolean).
 */
class StringReader {
public:
    explicit StringReader(std::string text) : text_(std::move(text)) {}

    int getCursor() const { return cursor_; }
    void setCursor(int cursor) { cursor_ = cursor; }
    std::string getString() const { return text_; }
    std::string getRemaining() const { return text_.substr(cursor_); }
    bool canRead() const { return cursor_ < static_cast<int>(text_.size()); }
    bool canRead(int length) const {
        return cursor_ + length <= static_cast<int>(text_.size());
    }

    char peek() const { return text_[cursor_]; }
    char peek(int offset) const { return text_[cursor_ + offset]; }

    char read() { return text_[cursor_++]; }
    void skip() { ++cursor_; }
    void skip(int amount) { cursor_ += amount; }
    void skipWhitespace();

    // Brigadier isAllowedInUnquotedString: [0-9A-Za-z_\-.+].
    static bool isAllowedInUnquotedString(char c);
    static bool isQuotedStringStart(char c) { return c == '"' || c == '\''; }

    std::string readString();          // quoted or unquoted run
    std::string readUnquotedString();  // until whitespace (same set)
    std::string readQuotedString();    // "..." or '...' with \" escapes
    std::string readStringUntil(char terminator);
    void expect(char c);
    int readInt();
    double readDouble();
    bool readBoolean();

private:
    std::string text_;
    int cursor_ = 0;
};

} // namespace server::command
