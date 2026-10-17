#include "util/text/Text.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace Texts {
namespace {

constexpr const char* SECTION_SIGN = "\xC2\xA7";

bool effectiveFlag(const std::optional<bool>& value,
                   const std::shared_ptr<Style>& parent,
                   bool (Style::*getter)() const) {
    if (value.has_value()) return *value;
    return parent ? (parent.get()->*getter)() : false;
}

}

std::string formattingCode(Formatting formatting) {
    static const char codes[] = "0123456789abcdefklmnor";
    const auto index = static_cast<std::size_t>(formatting);
    if (index >= sizeof(codes) - 1) return {};
    return std::string(SECTION_SIGN) + codes[index];
}

bool isColor(Formatting formatting) {
    return formatting >= Formatting::BLACK && formatting <= Formatting::WHITE;
}

bool isModifier(Formatting formatting) {
    return formatting >= Formatting::OBFUSCATED && formatting <= Formatting::ITALIC;
}

std::optional<Formatting> Style::getColor() const {
    if (color_) return color_;
    return parent_ ? parent_->getColor() : std::nullopt;
}

bool Style::isBold() const { return effectiveFlag(bold_, parent_, &Style::isBold); }
bool Style::isItalic() const { return effectiveFlag(italic_, parent_, &Style::isItalic); }
bool Style::isStrikethrough() const { return effectiveFlag(strikethrough_, parent_, &Style::isStrikethrough); }
bool Style::isUnderlined() const { return effectiveFlag(underline_, parent_, &Style::isUnderlined); }
bool Style::isObfuscated() const { return effectiveFlag(obfuscated_, parent_, &Style::isObfuscated); }

bool Style::isEmpty() const {
    return !color_ && !bold_ && !italic_ && !strikethrough_ && !underline_ && !obfuscated_ &&
           !clickEvent_ && !hoverEvent_ && !insertion_;
}

std::shared_ptr<ClickEvent> Style::getClickEvent() const {
    return clickEvent_ ? clickEvent_ : (parent_ ? parent_->getClickEvent() : nullptr);
}

std::shared_ptr<HoverEvent> Style::getHoverEvent() const {
    return hoverEvent_ ? hoverEvent_ : (parent_ ? parent_->getHoverEvent() : nullptr);
}

std::optional<std::string> Style::getInsertion() const {
    return insertion_ ? insertion_ : (parent_ ? parent_->getInsertion() : std::nullopt);
}

Style& Style::setColor(std::optional<Formatting> color) { color_ = color; return *this; }
Style& Style::setBold(std::optional<bool> bold) { bold_ = bold; return *this; }
Style& Style::setItalic(std::optional<bool> italic) { italic_ = italic; return *this; }
Style& Style::setStrikethrough(std::optional<bool> strikethrough) { strikethrough_ = strikethrough; return *this; }
Style& Style::setUnderline(std::optional<bool> underline) { underline_ = underline; return *this; }
Style& Style::setObfuscated(std::optional<bool> obfuscated) { obfuscated_ = obfuscated; return *this; }
Style& Style::setClickEvent(std::shared_ptr<ClickEvent> event) { clickEvent_ = std::move(event); return *this; }
Style& Style::setHoverEvent(std::shared_ptr<HoverEvent> event) { hoverEvent_ = std::move(event); return *this; }
Style& Style::setInsertion(std::optional<std::string> insertion) { insertion_ = std::move(insertion); return *this; }
Style& Style::setParent(std::shared_ptr<Style> parent) { parent_ = std::move(parent); return *this; }

std::string Style::asString() const {
    std::string result;
    if (const auto color = getColor()) result += formattingCode(*color);
    if (isBold()) result += formattingCode(Formatting::BOLD);
    if (isItalic()) result += formattingCode(Formatting::ITALIC);
    if (isUnderlined()) result += formattingCode(Formatting::UNDERLINE);
    if (isObfuscated()) result += formattingCode(Formatting::OBFUSCATED);
    if (isStrikethrough()) result += formattingCode(Formatting::STRIKETHROUGH);
    return result;
}

Style Style::copy() const {
    Style result;
    result.setColor(getColor());
    result.setBold(isBold());
    result.setItalic(isItalic());
    result.setStrikethrough(isStrikethrough());
    result.setUnderline(isUnderlined());
    result.setObfuscated(isObfuscated());
    result.setClickEvent(getClickEvent());
    result.setHoverEvent(getHoverEvent());
    result.setInsertion(getInsertion());
    return result;
}

Style Style::deepCopy() const {
    Style result(*this);
    if (parent_) result.parent_ = std::make_shared<Style>(parent_->deepCopy());
    return result;
}

bool Style::equals(const Style& other) const {
    const auto click = getClickEvent();
    const auto otherClick = other.getClickEvent();
    const auto hover = getHoverEvent();
    const auto otherHover = other.getHoverEvent();
    return getColor() == other.getColor() && isBold() == other.isBold() &&
           isItalic() == other.isItalic() && isStrikethrough() == other.isStrikethrough() &&
           isUnderlined() == other.isUnderlined() && isObfuscated() == other.isObfuscated() &&
           ((!click && !otherClick) || (click && otherClick && click->equals(*otherClick))) &&
           ((!hover && !otherHover) || (hover && otherHover && hover->equals(*otherHover))) &&
           getInsertion() == other.getInsertion();
}

std::size_t Style::hashCode() const {
    std::size_t hash = std::hash<int>{}(getColor() ? static_cast<int>(*getColor()) : -1);
    const bool flags[] = {isBold(), isItalic(), isStrikethrough(), isUnderlined(), isObfuscated()};
    for (const bool flag : flags) hash = hash * 31 + std::hash<bool>{}(flag);
    if (const auto insertion = getInsertion()) hash = hash * 31 + std::hash<std::string>{}(*insertion);
    if (const auto click = getClickEvent()) hash = hash * 31 + click->hashCode();
    if (const auto hover = getHoverEvent()) hash = hash * 31 + hover->hashCode();
    return hash;
}

Text& Text::setStyle(const Style& style) {
    style_ = std::make_shared<Style>(style);
    for (const auto& sibling : siblings_) sibling->getStyle().setParent(style_);
    return *this;
}

Style& Text::getStyle() { return *style_; }
const Style& Text::getStyle() const { return *style_; }

Text& Text::append(const std::string& text) {
    return append(std::make_shared<LiteralText>(text));
}

Text& Text::append(const Text& text) { return append(text.copy()); }

Text& Text::append(Ptr text) {
    if (!text) return *this;
    text->getStyle().setParent(style_);
    siblings_.push_back(std::move(text));
    return *this;
}

const std::vector<Text::Ptr>& Text::getSiblings() const { return siblings_; }

void Text::collectNodes(std::vector<const Text*>& nodes) const {
    nodes.push_back(this);
    for (const auto& sibling : siblings_) sibling->collectNodes(nodes);
}

std::vector<const Text*> Text::stream() const {
    std::vector<const Text*> nodes;
    collectNodes(nodes);
    return nodes;
}

std::string Text::getString() const {
    std::string result;
    for (const Text* text : stream()) result += text->asString();
    return result;
}

std::string Text::asTruncatedString(std::size_t length) const {
    std::string result;
    for (const Text* text : stream()) {
        if (result.size() >= length) break;
        const std::string part = text->asString();
        result.append(part, 0, std::min(length - result.size(), part.size()));
    }
    return result;
}

std::string Text::asFormattedString() const {
    std::string result;
    std::string previousStyle;
    for (const Text* text : stream()) {
        const std::string content = text->asString();
        if (content.empty()) continue;
        const std::string currentStyle = text->getStyle().asString();
        if (currentStyle != previousStyle) {
            if (!previousStyle.empty()) result += formattingCode(Formatting::RESET);
            result += currentStyle;
            previousStyle = currentStyle;
        }
        result += content;
    }
    if (!previousStyle.empty()) result += formattingCode(Formatting::RESET);
    return result;
}

std::vector<Text::Ptr> Text::streamCopied() const {
    std::vector<Ptr> result;
    for (const Text* text : stream()) result.push_back(copyWithoutChildren(*text));
    return result;
}

void Text::copyBaseTo(Text& target, bool deepCopyChildren) const {
    target.setStyle(deepCopyChildren ? style_->deepCopy() : style_->copy());
    if (deepCopyChildren) {
        for (const auto& sibling : siblings_) target.append(sibling->deepCopy());
    }
}

Text::Ptr Text::deepCopy() const {
    Ptr result = copy();
    copyBaseTo(*result, true);
    return result;
}

Text& Text::styled(const std::function<void(Style&)>& transformer) {
    transformer(*style_);
    return *this;
}

Text& Text::formatted(const std::vector<Formatting>& formatting) {
    for (const auto value : formatting) this->formatted(value);
    return *this;
}

Text& Text::formatted(Formatting formatting) {
    Style& style = getStyle();
    if (isColor(formatting)) style.setColor(formatting);
    switch (formatting) {
    case Formatting::OBFUSCATED: style.setObfuscated(true); break;
    case Formatting::BOLD: style.setBold(true); break;
    case Formatting::STRIKETHROUGH: style.setStrikethrough(true); break;
    case Formatting::UNDERLINE: style.setUnderline(true); break;
    case Formatting::ITALIC: style.setItalic(true); break;
    default: break;
    }
    return *this;
}

Text::Ptr Text::copyWithoutChildren(const Text& text) {
    Ptr result = text.copy();
    result->setStyle(text.getStyle().copy());
    return result;
}

LiteralText::LiteralText(std::string text) : text_(std::move(text)) {}
const std::string& LiteralText::getRawString() const { return text_; }
std::string LiteralText::asString() const { return text_; }

Text::Ptr LiteralText::copy() const {
    auto result = std::make_shared<LiteralText>(text_);
    copyBaseTo(*result, false);
    return result;
}

}