#pragma once

#include "util/text/BaseText.h"
#include "util/text/JsonValue.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace Texts {

class ClickEvent {
public:
    enum class Action { OPEN_URL, OPEN_FILE, RUN_COMMAND, SUGGEST_COMMAND, CHANGE_PAGE };

    ClickEvent(Action action, std::string value);
    Action getAction() const;
    const std::string& getValue() const;
    bool equals(const ClickEvent& other) const;
    std::size_t hashCode() const;
    std::string toString() const;

    static std::string actionName(Action action);
    static std::optional<Action> actionByName(const std::string& name);
    static bool isUserDefinable(Action action);

private:
    Action action_;
    std::string value_;
};

class HoverEvent {
public:
    enum class Action { SHOW_TEXT, SHOW_ITEM, SHOW_ENTITY };

    HoverEvent(Action action, Text::Ptr value);
    Action getAction() const;
    const Text::Ptr& getValue() const;
    bool equals(const HoverEvent& other) const;
    std::size_t hashCode() const;
    std::string toString() const;

    static std::string actionName(Action action);
    static std::optional<Action> actionByName(const std::string& name);
    static bool isUserDefinable(Action action);

private:
    Action action_;
    Text::Ptr value_;
};

struct ParseContext {
    std::function<std::string(const std::string&)> translate;
    std::function<std::string(const std::string&)> resolveKeybind;
    std::function<std::optional<std::string>(const std::string&, const std::string&)> resolveScore;
    std::function<std::vector<std::string>(const std::string&)> resolveSelector;
    std::function<std::vector<std::string>(const std::string&, const std::string&, const std::string&)> resolveNbt;
    std::function<Text::Ptr(const std::string&)> parseComponentJson;
};

class ParsableText {
public:
    virtual ~ParsableText() = default;
    virtual Text::Ptr parse(const ParseContext& context, const Text::Ptr& sender, int depth) const = 0;
};

class KeybindText final : public BaseText {
public:
    using Resolver = std::function<std::string(const std::string&)>;

    explicit KeybindText(std::string key);
    const std::string& getKey() const;
    std::string asString() const override;
    Text::Ptr copy() const override;
    static void setResolver(Resolver resolver);

private:
    std::string key_;
    static Resolver resolver_;
};

class ScoreText final : public BaseText, public ParsableText {
public:
    ScoreText(std::string name, std::string objective);
    const std::string& getName() const;
    const std::string& getObjective() const;
    const std::string& getScore() const;
    void setScore(std::string score);
    std::string asString() const override;
    Text::Ptr copy() const override;
    Text::Ptr parse(const ParseContext& context, const Text::Ptr& sender, int depth) const override;

private:
    std::string name_;
    std::string objective_;
    std::string score_;
};

class SelectorText final : public BaseText, public ParsableText {
public:
    explicit SelectorText(std::string pattern);
    const std::string& getPattern() const;
    std::string asString() const override;
    Text::Ptr copy() const override;
    Text::Ptr parse(const ParseContext& context, const Text::Ptr& sender, int depth) const override;

private:
    std::string pattern_;
};

class NbtText : public BaseText, public ParsableText {
public:
    class BlockNbtText;
    class EntityNbtText;

    const std::string& getPath() const;
    bool shouldInterpret() const;
    std::string asString() const override;
    Text::Ptr parse(const ParseContext& context, const Text::Ptr& sender, int depth) const override;

protected:
    NbtText(std::string path, bool interpret, std::string sourceKind, std::string source);
    std::string path_;
    bool interpret_;
    std::string sourceKind_;
    std::string source_;
};

class NbtText::BlockNbtText final : public NbtText {
public:
    BlockNbtText(std::string path, bool interpret, std::string position);
    const std::string& getPos() const;
    Text::Ptr copy() const override;

private:
    std::string position_;
};

class NbtText::EntityNbtText final : public NbtText {
public:
    EntityNbtText(std::string path, bool interpret, std::string selector);
    const std::string& getSelector() const;
    Text::Ptr copy() const override;

private:
    std::string selector_;
};

class TranslationException : public std::invalid_argument {
public:
    explicit TranslationException(const std::string& message);
};

class TranslatableText final : public BaseText, public ParsableText {
public:
    using Argument = std::variant<std::string, Text::Ptr>;
    using Arguments = std::vector<Argument>;
    using Resolver = std::function<std::string(const std::string&)>;

    explicit TranslatableText(std::string key, Arguments arguments = {});
    const std::string& getKey() const;
    const Arguments& getArgs() const;
    std::string asString() const override;
    std::vector<const Text*> stream() const override;
    Text::Ptr copy() const override;
    Text& setStyle(const Style& style) override;
    Text::Ptr parse(const ParseContext& context, const Text::Ptr& sender, int depth) const override;
    static void setResolver(Resolver resolver);

private:
    std::string translate(const Resolver& resolver) const;
    std::vector<Text::Ptr> buildTranslations() const;
    std::string key_;
    Arguments arguments_;
    Resolver resolverOverride_;
    mutable std::vector<Text::Ptr> translations_;
    static Resolver resolver_;
};

class Texts {
public:
    static Text::Ptr setStyleIfAbsent(Text::Ptr text, const Style& style);
    static Text::Ptr parse(const ParseContext& context, const Text::Ptr& text,
                           const Text::Ptr& sender = nullptr, int depth = 0);
    static Text::Ptr join(const std::vector<Text::Ptr>& elements);
    static Text::Ptr bracketed(const Text::Ptr& text);
    static Text::Ptr toText(const std::string& message);

    template <typename T, typename Transform>
    static Text::Ptr join(const std::vector<T>& elements, Transform transform) {
        if (elements.empty()) return std::make_shared<LiteralText>("");
        if (elements.size() == 1) return transform(elements.front());
        auto result = std::make_shared<LiteralText>("");
        bool first = true;
        for (const auto& element : elements) {
            if (!first) result->append(std::make_shared<LiteralText>(", ")->formatted(Formatting::GRAY));
            result->append(transform(element));
            first = false;
        }
        return result;
    }

    template <typename T, typename Transform>
    static Text::Ptr joinOrdered(std::vector<T> elements, Transform transform) {
        std::sort(elements.begin(), elements.end());
        return join(elements, transform);
    }
};

class Style::Serializer {
public:
    JsonValue serialize(const Style& style) const;
    Style deserialize(const JsonValue& json) const;
};

class Text::Serializer {
public:
    static std::string toJson(const Text& text);
    static JsonValue toJsonTree(const Text& text);
    static Text::Ptr fromJson(const std::string& json);
    static Text::Ptr fromJson(const JsonValue& json);
};

}