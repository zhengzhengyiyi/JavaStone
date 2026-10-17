#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Texts {

class ClickEvent;
class HoverEvent;
class JsonValue;

enum class Formatting {
    BLACK,
    DARK_BLUE,
    DARK_GREEN,
    DARK_AQUA,
    DARK_RED,
    DARK_PURPLE,
    GOLD,
    GRAY,
    DARK_GRAY,
    BLUE,
    GREEN,
    AQUA,
    RED,
    LIGHT_PURPLE,
    YELLOW,
    WHITE,
    OBFUSCATED,
    BOLD,
    STRIKETHROUGH,
    UNDERLINE,
    ITALIC,
    RESET
};

std::string formattingCode(Formatting formatting);
bool isColor(Formatting formatting);
bool isModifier(Formatting formatting);

class Style {
public:
    class Serializer;

    std::optional<Formatting> getColor() const;
    bool isBold() const;
    bool isItalic() const;
    bool isStrikethrough() const;
    bool isUnderlined() const;
    bool isObfuscated() const;
    bool isEmpty() const;
    std::shared_ptr<ClickEvent> getClickEvent() const;
    std::shared_ptr<HoverEvent> getHoverEvent() const;
    std::optional<std::string> getInsertion() const;

    Style& setColor(std::optional<Formatting> color);
    Style& setBold(std::optional<bool> bold);
    Style& setItalic(std::optional<bool> italic);
    Style& setStrikethrough(std::optional<bool> strikethrough);
    Style& setUnderline(std::optional<bool> underline);
    Style& setObfuscated(std::optional<bool> obfuscated);
    Style& setClickEvent(std::shared_ptr<ClickEvent> event);
    Style& setHoverEvent(std::shared_ptr<HoverEvent> event);
    Style& setInsertion(std::optional<std::string> insertion);
    Style& setParent(std::shared_ptr<Style> parent);

    std::string asString() const;
    Style copy() const;
    Style deepCopy() const;
    bool equals(const Style& other) const;
    std::size_t hashCode() const;

private:
    friend class Serializer;
    std::optional<Formatting> color_;
    std::optional<bool> bold_;
    std::optional<bool> italic_;
    std::optional<bool> strikethrough_;
    std::optional<bool> underline_;
    std::optional<bool> obfuscated_;
    std::shared_ptr<ClickEvent> clickEvent_;
    std::shared_ptr<HoverEvent> hoverEvent_;
    std::optional<std::string> insertion_;
    std::shared_ptr<Style> parent_;
};

class Text {
public:
    using Ptr = std::shared_ptr<Text>;
    class Serializer;

    virtual ~Text() = default;
    virtual std::string asString() const = 0;
    virtual Ptr copy() const = 0;

    virtual Text& setStyle(const Style& style);
    Style& getStyle();
    const Style& getStyle() const;
    Text& append(const std::string& text);
    Text& append(const Text& text);
    Text& append(Ptr text);
    const std::vector<Ptr>& getSiblings() const;

    std::string getString() const;
    std::string asTruncatedString(std::size_t length) const;
    std::string asFormattedString() const;
    virtual std::vector<const Text*> stream() const;
    std::vector<Ptr> streamCopied() const;
    Ptr deepCopy() const;
    Text& styled(const std::function<void(Style&)>& transformer);
    Text& formatted(const std::vector<Formatting>& formatting);
    Text& formatted(Formatting formatting);
    static Ptr copyWithoutChildren(const Text& text);

protected:
    Text() = default;
    void copyBaseTo(Text& target, bool deepCopyChildren) const;
    void collectNodes(std::vector<const Text*>& nodes) const;

protected:
    std::shared_ptr<Style> style_ = std::make_shared<Style>();
    std::vector<Ptr> siblings_;
};

class LiteralText final : public Text {
public:
    explicit LiteralText(std::string text);
    const std::string& getRawString() const;
    std::string asString() const override;
    Ptr copy() const override;

private:
    std::string text_;
};

}
