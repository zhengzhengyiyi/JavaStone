#include "util/text/TextPackage.h"

#include <array>
#include <stdexcept>
#include <utility>

namespace Texts {
namespace {

const std::array<const char*, 22> FORMATTING_NAMES = {
    "black", "dark_blue", "dark_green", "dark_aqua", "dark_red", "dark_purple",
    "gold", "gray", "dark_gray", "blue", "green", "aqua", "red", "light_purple",
    "yellow", "white", "obfuscated", "bold", "strikethrough", "underline", "italic", "reset"
};

std::string formattingName(Formatting formatting) {
    const auto index = static_cast<std::size_t>(formatting);
    return index < FORMATTING_NAMES.size() ? FORMATTING_NAMES[index] : std::string{};
}

std::optional<Formatting> parseFormatting(const JsonValue& json) {
    if (!json.isString()) return std::nullopt;
    for (std::size_t index = 0; index < FORMATTING_NAMES.size(); ++index) {
        if (json.asString() == FORMATTING_NAMES[index]) return static_cast<Formatting>(index);
    }
    return std::nullopt;
}

std::string primitiveString(const JsonValue& json) {
    if (json.isString()) return json.asString();
    if (json.isBool()) return json.asBool() ? "true" : "false";
    if (json.isNumber()) return json.dump();
    throw std::invalid_argument("Expected a JSON primitive string");
}

void addBaseFields(JsonValue::Object& object, const Text& text) {
    const JsonValue style = Style::Serializer{}.serialize(text.getStyle());
    if (!style.isNull()) {
        for (const auto& entry : style.asObject()) object[entry.first] = entry.second;
    }
    const auto& siblings = text.getSiblings();
    if (!siblings.empty()) {
        JsonValue::Array extra;
        extra.reserve(siblings.size());
        for (const auto& sibling : siblings) extra.push_back(Text::Serializer::toJsonTree(*sibling));
        object["extra"] = std::move(extra);
    }
}

}

JsonValue Style::Serializer::serialize(const Style& style) const {
    if (style.isEmpty()) return nullptr;
    JsonValue::Object object;
    if (style.bold_) object["bold"] = *style.bold_;
    if (style.italic_) object["italic"] = *style.italic_;
    if (style.underline_) object["underlined"] = *style.underline_;
    if (style.strikethrough_) object["strikethrough"] = *style.strikethrough_;
    if (style.obfuscated_) object["obfuscated"] = *style.obfuscated_;
    if (style.color_) object["color"] = formattingName(*style.color_);
    if (style.insertion_) object["insertion"] = *style.insertion_;
    if (style.clickEvent_) {
        object["clickEvent"] = JsonValue::Object{
            {"action", ClickEvent::actionName(style.clickEvent_->getAction())},
            {"value", style.clickEvent_->getValue()}
        };
    }
    if (style.hoverEvent_) {
        JsonValue value = style.hoverEvent_->getValue()
            ? Text::Serializer::toJsonTree(*style.hoverEvent_->getValue()) : JsonValue(nullptr);
        object["hoverEvent"] = JsonValue::Object{
            {"action", HoverEvent::actionName(style.hoverEvent_->getAction())},
            {"value", std::move(value)}
        };
    }
    return object;
}

Style Style::Serializer::deserialize(const JsonValue& json) const {
    Style style;
    if (!json.isObject()) return style;
    const auto& object = json.asObject();
    if (const auto it = object.find("bold"); it != object.end() && it->second.isBool()) style.setBold(it->second.asBool());
    if (const auto it = object.find("italic"); it != object.end() && it->second.isBool()) style.setItalic(it->second.asBool());
    if (const auto it = object.find("underlined"); it != object.end() && it->second.isBool()) style.setUnderline(it->second.asBool());
    if (const auto it = object.find("strikethrough"); it != object.end() && it->second.isBool()) style.setStrikethrough(it->second.asBool());
    if (const auto it = object.find("obfuscated"); it != object.end() && it->second.isBool()) style.setObfuscated(it->second.asBool());
    if (const auto it = object.find("color"); it != object.end()) style.setColor(parseFormatting(it->second));
    if (const auto it = object.find("insertion"); it != object.end() && it->second.isString()) style.setInsertion(it->second.asString());

    if (const auto it = object.find("clickEvent"); it != object.end() && it->second.isObject()) {
        const auto& event = it->second;
        if (event.contains("action") && event.contains("value") && event.at("action").isString()) {
            const auto action = ClickEvent::actionByName(event.at("action").asString());
            if (action && ClickEvent::isUserDefinable(*action) && event.at("value").isString()) {
                style.setClickEvent(std::make_shared<ClickEvent>(*action, event.at("value").asString()));
            }
        }
    }
    if (const auto it = object.find("hoverEvent"); it != object.end() && it->second.isObject()) {
        const auto& event = it->second;
        if (event.contains("action") && event.contains("value") && event.at("action").isString()) {
            const auto action = HoverEvent::actionByName(event.at("action").asString());
            if (action && HoverEvent::isUserDefinable(*action)) {
                style.setHoverEvent(std::make_shared<HoverEvent>(*action, Text::Serializer::fromJson(event.at("value"))));
            }
        }
    }
    return style;
}

JsonValue Text::Serializer::toJsonTree(const Text& text) {
    JsonValue::Object object;
    addBaseFields(object, text);

    if (const auto literal = dynamic_cast<const LiteralText*>(&text)) {
        object["text"] = literal->getRawString();
    } else if (const auto translated = dynamic_cast<const TranslatableText*>(&text)) {
        object["translate"] = translated->getKey();
        if (!translated->getArgs().empty()) {
            JsonValue::Array arguments;
            for (const auto& argument : translated->getArgs()) {
                if (const auto value = std::get_if<std::string>(&argument)) arguments.emplace_back(*value);
                else if (const auto value = std::get_if<Text::Ptr>(&argument); value && *value) arguments.push_back(toJsonTree(**value));
                else arguments.emplace_back("null");
            }
            object["with"] = std::move(arguments);
        }
    } else if (const auto score = dynamic_cast<const ScoreText*>(&text)) {
        object["score"] = JsonValue::Object{
            {"name", score->getName()}, {"objective", score->getObjective()}, {"value", score->asString()}
        };
    } else if (const auto selector = dynamic_cast<const SelectorText*>(&text)) {
        object["selector"] = selector->getPattern();
    } else if (const auto keybind = dynamic_cast<const KeybindText*>(&text)) {
        object["keybind"] = keybind->getKey();
    } else if (const auto block = dynamic_cast<const NbtText::BlockNbtText*>(&text)) {
        object["nbt"] = block->getPath();
        object["interpret"] = block->shouldInterpret();
        object["block"] = block->getPos();
    } else if (const auto entity = dynamic_cast<const NbtText::EntityNbtText*>(&text)) {
        object["nbt"] = entity->getPath();
        object["interpret"] = entity->shouldInterpret();
        object["entity"] = entity->getSelector();
    } else {
        throw std::invalid_argument("Unsupported text node type for JSON serialization");
    }
    return object;
}

std::string Text::Serializer::toJson(const Text& text) { return toJsonTree(text).dump(); }

Text::Ptr Text::Serializer::fromJson(const std::string& json) {
    return fromJson(JsonValue::parse(json));
}

Text::Ptr Text::Serializer::fromJson(const JsonValue& json) {
    if (json.isString() || json.isNumber() || json.isBool()) return std::make_shared<LiteralText>(primitiveString(json));
    if (json.isArray()) {
        Text::Ptr result;
        for (const auto& item : json.asArray()) {
            auto component = fromJson(item);
            if (!result) result = std::move(component);
            else result->append(std::move(component));
        }
        return result;
    }
    if (!json.isObject()) throw std::invalid_argument("JSON value cannot be deserialized as text");

    const auto& object = json.asObject();
    Text::Ptr result;
    if (const auto it = object.find("text"); it != object.end()) {
        result = std::make_shared<LiteralText>(primitiveString(it->second));
    } else if (const auto it = object.find("translate"); it != object.end()) {
        TranslatableText::Arguments arguments;
        if (const auto with = object.find("with"); with != object.end()) {
            if (!with->second.isArray()) throw std::invalid_argument("'with' must be a JSON array");
            for (const auto& argument : with->second.asArray()) {
                auto parsed = fromJson(argument);
                const auto literal = std::dynamic_pointer_cast<LiteralText>(parsed);
                if (literal && literal->getStyle().isEmpty() && literal->getSiblings().empty()) arguments.emplace_back(literal->getRawString());
                else arguments.emplace_back(std::move(parsed));
            }
        }
        result = std::make_shared<TranslatableText>(primitiveString(it->second), std::move(arguments));
    } else if (const auto it = object.find("score"); it != object.end() && it->second.isObject()) {
        const auto& score = it->second;
        if (!score.contains("name") || !score.contains("objective")) throw std::invalid_argument("Score text requires name and objective");
        auto node = std::make_shared<ScoreText>(primitiveString(score.at("name")), primitiveString(score.at("objective")));
        if (score.contains("value")) node->setScore(primitiveString(score.at("value")));
        result = std::move(node);
    } else if (const auto it = object.find("selector"); it != object.end()) {
        result = std::make_shared<SelectorText>(primitiveString(it->second));
    } else if (const auto it = object.find("keybind"); it != object.end()) {
        result = std::make_shared<KeybindText>(primitiveString(it->second));
    } else if (const auto it = object.find("nbt"); it != object.end()) {
        const std::string path = primitiveString(it->second);
        const auto interpretValue = object.find("interpret");
        const bool interpret = interpretValue != object.end() && interpretValue->second.isBool() && interpretValue->second.asBool();
        if (const auto block = object.find("block"); block != object.end()) result = std::make_shared<NbtText::BlockNbtText>(path, interpret, primitiveString(block->second));
        else if (const auto entity = object.find("entity"); entity != object.end()) result = std::make_shared<NbtText::EntityNbtText>(path, interpret, primitiveString(entity->second));
        else throw std::invalid_argument("NBT text requires a block or entity source");
    } else {
        throw std::invalid_argument("Unknown text JSON object");
    }

    if (const auto extra = object.find("extra"); extra != object.end()) {
        if (!extra->second.isArray() || extra->second.asArray().empty()) throw std::invalid_argument("'extra' must be a non-empty JSON array");
        for (const auto& sibling : extra->second.asArray()) result->append(fromJson(sibling));
    }
    result->setStyle(Style::Serializer{}.deserialize(json));
    return result;
}

}