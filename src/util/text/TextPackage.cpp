#include "util/text/TextPackage.h"
#include "util/text/TranslationStorage.h"

#include <cctype>
#include <functional>
#include <sstream>
#include <utility>

namespace Texts {
namespace {

std::string joinStrings(const std::vector<std::string>& values) {
    std::string result;
    for (const auto& value : values) {
        if (!result.empty()) result += ", ";
        result += value;
    }
    return result;
}

Text::Ptr emptyText() {
    return std::make_shared<LiteralText>("");
}

}

ClickEvent::ClickEvent(Action action, std::string value) : action_(action), value_(std::move(value)) {}
ClickEvent::Action ClickEvent::getAction() const { return action_; }
const std::string& ClickEvent::getValue() const { return value_; }
bool ClickEvent::equals(const ClickEvent& other) const { return action_ == other.action_ && value_ == other.value_; }
std::size_t ClickEvent::hashCode() const {
    return std::hash<std::string>{}(value_) ^ (static_cast<std::size_t>(action_) << 1);
}
std::string ClickEvent::toString() const { return "ClickEvent{" + actionName(action_) + ", value='" + value_ + "'}"; }

std::string ClickEvent::actionName(Action action) {
    static const char* names[] = {"open_url", "open_file", "run_command", "suggest_command", "change_page"};
    return names[static_cast<std::size_t>(action)];
}

std::optional<ClickEvent::Action> ClickEvent::actionByName(const std::string& name) {
    for (int index = 0; index < 5; ++index) {
        const auto action = static_cast<Action>(index);
        if (actionName(action) == name) return action;
    }
    return std::nullopt;
}

bool ClickEvent::isUserDefinable(Action action) { return action != Action::OPEN_FILE; }

HoverEvent::HoverEvent(Action action, Text::Ptr value) : action_(action), value_(std::move(value)) {}
HoverEvent::Action HoverEvent::getAction() const { return action_; }
const Text::Ptr& HoverEvent::getValue() const { return value_; }
bool HoverEvent::equals(const HoverEvent& other) const {
    return action_ == other.action_ && ((!value_ && !other.value_) ||
           (value_ && other.value_ && value_->getString() == other.value_->getString()));
}
std::size_t HoverEvent::hashCode() const {
    return std::hash<std::string>{}(value_ ? value_->getString() : std::string{}) ^
           (static_cast<std::size_t>(action_) << 1);
}
std::string HoverEvent::toString() const {
    return "HoverEvent{" + actionName(action_) + ", value='" + (value_ ? value_->getString() : "") + "'}";
}

std::string HoverEvent::actionName(Action action) {
    static const char* names[] = {"show_text", "show_item", "show_entity"};
    return names[static_cast<std::size_t>(action)];
}

std::optional<HoverEvent::Action> HoverEvent::actionByName(const std::string& name) {
    for (int index = 0; index < 3; ++index) {
        const auto action = static_cast<Action>(index);
        if (actionName(action) == name) return action;
    }
    return std::nullopt;
}

bool HoverEvent::isUserDefinable(Action) { return true; }

KeybindText::Resolver KeybindText::resolver_ = [](const std::string& key) { return key; };
KeybindText::KeybindText(std::string key) : key_(std::move(key)) {}
const std::string& KeybindText::getKey() const { return key_; }
std::string KeybindText::asString() const { return resolver_ ? resolver_(key_) : key_; }
Text::Ptr KeybindText::copy() const {
    auto result = std::make_shared<KeybindText>(key_);
    copyBaseTo(*result, false);
    return result;
}
void KeybindText::setResolver(Resolver resolver) { resolver_ = std::move(resolver); }

ScoreText::ScoreText(std::string name, std::string objective)
    : name_(std::move(name)), objective_(std::move(objective)) {}
const std::string& ScoreText::getName() const { return name_; }
const std::string& ScoreText::getObjective() const { return objective_; }
const std::string& ScoreText::getScore() const { return score_; }
void ScoreText::setScore(std::string score) { score_ = std::move(score); }
std::string ScoreText::asString() const { return score_; }
Text::Ptr ScoreText::copy() const {
    auto result = std::make_shared<ScoreText>(name_, objective_);
    result->score_ = score_;
    copyBaseTo(*result, false);
    return result;
}
Text::Ptr ScoreText::parse(const ParseContext& context, const Text::Ptr&, int) const {
    auto result = std::make_shared<ScoreText>(name_, objective_);
    result->score_ = score_;
    if (context.resolveScore) {
        if (const auto resolved = context.resolveScore(name_, objective_)) result->score_ = *resolved;
        else result->score_.clear();
    }
    return result;
}

SelectorText::SelectorText(std::string pattern) : pattern_(std::move(pattern)) {}
const std::string& SelectorText::getPattern() const { return pattern_; }
std::string SelectorText::asString() const { return pattern_; }
Text::Ptr SelectorText::copy() const {
    auto result = std::make_shared<SelectorText>(pattern_);
    copyBaseTo(*result, false);
    return result;
}
Text::Ptr SelectorText::parse(const ParseContext& context, const Text::Ptr&, int) const {
    return std::make_shared<LiteralText>(context.resolveSelector ? joinStrings(context.resolveSelector(pattern_)) : "");
}

NbtText::NbtText(std::string path, bool interpret, std::string sourceKind, std::string source)
    : path_(std::move(path)), interpret_(interpret), sourceKind_(std::move(sourceKind)), source_(std::move(source)) {}
const std::string& NbtText::getPath() const { return path_; }
bool NbtText::shouldInterpret() const { return interpret_; }
std::string NbtText::asString() const { return {}; }
Text::Ptr NbtText::parse(const ParseContext& context, const Text::Ptr&, int depth) const {
    if (!context.resolveNbt) return emptyText();
    std::vector<Text::Ptr> values;
    for (const auto& value : context.resolveNbt(sourceKind_, source_, path_)) {
        if (interpret_ && context.parseComponentJson) {
            if (auto parsed = context.parseComponentJson(value)) values.push_back(Texts::parse(context, parsed, nullptr, depth + 1));
        } else {
            values.push_back(std::make_shared<LiteralText>(value));
        }
    }
    return Texts::join(values);
}

NbtText::BlockNbtText::BlockNbtText(std::string path, bool interpret, std::string position)
    : NbtText(std::move(path), interpret, "block", position), position_(std::move(position)) {}
const std::string& NbtText::BlockNbtText::getPos() const { return position_; }
Text::Ptr NbtText::BlockNbtText::copy() const {
    auto result = std::make_shared<BlockNbtText>(path_, interpret_, position_);
    copyBaseTo(*result, false);
    return result;
}

NbtText::EntityNbtText::EntityNbtText(std::string path, bool interpret, std::string selector)
    : NbtText(std::move(path), interpret, "entity", selector), selector_(std::move(selector)) {}
const std::string& NbtText::EntityNbtText::getSelector() const { return selector_; }
Text::Ptr NbtText::EntityNbtText::copy() const {
    auto result = std::make_shared<EntityNbtText>(path_, interpret_, selector_);
    copyBaseTo(*result, false);
    return result;
}

TranslationException::TranslationException(const std::string& message) : std::invalid_argument(message) {}

TranslatableText::Resolver TranslatableText::resolver_ = [](const std::string& key) {
    return I18n::translate(key);
};
TranslatableText::TranslatableText(std::string key, Arguments arguments)
    : key_(std::move(key)), arguments_(std::move(arguments)) {
    for (auto& argument : arguments_) {
        if (auto text = std::get_if<Text::Ptr>(&argument); text && *text) {
            *text = (*text)->deepCopy();
            (*text)->getStyle().setParent(style_);
        }
    }
}
const std::string& TranslatableText::getKey() const { return key_; }
const TranslatableText::Arguments& TranslatableText::getArgs() const { return arguments_; }
std::string TranslatableText::translate(const Resolver& resolver) const { return resolver ? resolver(key_) : key_; }

std::string TranslatableText::asString() const {
    const auto parts = buildTranslations();
    std::string result;
    for (const auto& part : parts) result += part->asString();
    return result;
}

std::vector<Text::Ptr> TranslatableText::buildTranslations() const {
    const std::string pattern = translate(resolverOverride_ ? resolverOverride_ : resolver_);
    std::vector<Text::Ptr> result;
    const auto addLiteral = [this, &result](std::string value) {
        auto literal = std::make_shared<LiteralText>(std::move(value));
        literal->getStyle().setParent(style_);
        result.push_back(std::move(literal));
    };
    std::size_t sequential = 0;
    for (std::size_t index = 0; index < pattern.size();) {
        if (pattern[index] != '%') {
            const std::size_t start = index++;
            while (index < pattern.size() && pattern[index] != '%') ++index;
            addLiteral(pattern.substr(start, index - start));
            continue;
        }
        const std::size_t start = index++;
        std::size_t argumentIndex = sequential;
        bool explicitIndex = false;
        std::size_t digitsStart = index;
        while (index < pattern.size() && std::isdigit(static_cast<unsigned char>(pattern[index]))) ++index;
        if (index > digitsStart && index < pattern.size() && pattern[index] == '$') {
            argumentIndex = static_cast<std::size_t>(std::stoul(pattern.substr(digitsStart, index - digitsStart))) - 1;
            explicitIndex = true;
            ++index;
        } else {
            index = digitsStart;
        }
        const std::size_t specifierWidth = index - start;
        if (index >= pattern.size()) throw TranslationException("Incomplete format specifier in " + key_);
        const char conversion = pattern[index++];
        if (conversion == '%' && specifierWidth == 1) {
            addLiteral("%");
            continue;
        }
        if (conversion == 'd' || conversion == 'f') {
            if (argumentIndex >= arguments_.size()) {
                throw TranslationException("Invalid index " + std::to_string(argumentIndex) + " requested for " + key_);
            }
            const auto& argument = arguments_[argumentIndex];
            if (const auto string = std::get_if<std::string>(&argument)) addLiteral(*string);
            else if (const auto text = std::get_if<Text::Ptr>(&argument); text && *text) result.push_back(*text);
            if (!explicitIndex) ++sequential;
            continue;
        }
        if (conversion != 's') throw TranslationException("Unsupported format: '" + pattern.substr(start, index - start) + "'");
        if (argumentIndex >= arguments_.size()) throw TranslationException("Invalid index " + std::to_string(argumentIndex) + " requested for " + key_);
        const auto& argument = arguments_[argumentIndex];
        if (const auto string = std::get_if<std::string>(&argument)) addLiteral(*string);
        else if (const auto text = std::get_if<Text::Ptr>(&argument); text && *text) result.push_back(*text);
        if (!explicitIndex) ++sequential;
    }
    return result;
}

std::vector<const Text*> TranslatableText::stream() const {
    translations_ = buildTranslations();
    std::vector<const Text*> result;
    for (const auto& translation : translations_) {
        const auto nodes = translation->stream();
        result.insert(result.end(), nodes.begin(), nodes.end());
    }
    for (const auto& sibling : getSiblings()) {
        const auto nodes = sibling->stream();
        result.insert(result.end(), nodes.begin(), nodes.end());
    }
    return result;
}

Text& TranslatableText::setStyle(const Style& style) {
    Text::setStyle(style);
    for (const auto& argument : arguments_) {
        if (const auto text = std::get_if<Text::Ptr>(&argument); text && *text) (*text)->getStyle().setParent(style_);
    }
    for (const auto& translation : translations_) translation->getStyle().setParent(style_);
    return *this;
}

Text::Ptr TranslatableText::copy() const {
    Arguments arguments;
    arguments.reserve(arguments_.size());
    for (const auto& argument : arguments_) {
        if (const auto text = std::get_if<Text::Ptr>(&argument); text && *text) arguments.emplace_back((*text)->deepCopy());
        else arguments.push_back(argument);
    }
    auto result = std::make_shared<TranslatableText>(key_, std::move(arguments));
    result->resolverOverride_ = resolverOverride_;
    copyBaseTo(*result, false);
    return result;
}

Text::Ptr TranslatableText::parse(const ParseContext& context, const Text::Ptr& sender, int depth) const {
    Arguments arguments;
    arguments.reserve(arguments_.size());
    for (const auto& argument : arguments_) {
        if (const auto text = std::get_if<Text::Ptr>(&argument); text && *text) {
            arguments.emplace_back(Texts::parse(context, *text, sender, depth + 1));
        } else {
            arguments.push_back(argument);
        }
    }
    auto result = std::make_shared<TranslatableText>(key_, std::move(arguments));
    result->resolverOverride_ = context.translate;
    return result;
}
void TranslatableText::setResolver(Resolver resolver) { resolver_ = std::move(resolver); }

Text::Ptr Texts::setStyleIfAbsent(Text::Ptr text, const Style& style) {
    if (!text || style.isEmpty()) return text;
    if (text->getStyle().isEmpty()) return text->setStyle(style.deepCopy()), text;
    auto wrapper = std::make_shared<LiteralText>("");
    wrapper->append(text);
    wrapper->setStyle(style.deepCopy());
    return wrapper;
}

Text::Ptr Texts::parse(const ParseContext& context, const Text::Ptr& text, const Text::Ptr& sender, int depth) {
    if (!text) return emptyText();
    if (depth > 100) return text;
    Text::Ptr result;
    if (const auto parsable = dynamic_cast<const ParsableText*>(text.get())) {
        result = parsable->parse(context, sender, depth + 1);
    } else {
        result = text->copy();
    }
    for (const auto& sibling : text->getSiblings()) result->append(parse(context, sibling, sender, depth + 1));
    return setStyleIfAbsent(std::move(result), text->getStyle());
}

Text::Ptr Texts::join(const std::vector<Text::Ptr>& elements) {
    return join<Text::Ptr>(elements, [](const Text::Ptr& element) { return element; });
}

Text::Ptr Texts::bracketed(const Text::Ptr& text) {
    auto result = std::make_shared<LiteralText>("[");
    result->append(text ? text : emptyText()).append("]");
    return result;
}

Text::Ptr Texts::toText(const std::string& message) { return std::make_shared<LiteralText>(message); }

}