#include "util/text/BaseText.h"
#include "util/text/TextPackage.h"

#include <functional>
#include <string>

namespace Texts {
Text& BaseText::append(const std::string& text) {
    return Text::append(text);
}

Text& BaseText::append(const Text& text) {
    return Text::append(text);
}

Text& BaseText::append(Text::Ptr text) {
    return Text::append(std::move(text));
}

const std::vector<Text::Ptr>& BaseText::getSiblings() const {
    return this->siblings_;
}

Text& BaseText::setStyle(const Style& style) {
    Text::setStyle(style);
    for (const auto& sibling : this->siblings_) {
        sibling->getStyle().setParent(this->style_);
    }
    return *this;
}

Style& BaseText::getStyle() {
    if (!this->style_) {
        this->style_ = std::make_shared<Style>();
        for (const auto& sibling : this->siblings_) {
            sibling->getStyle().setParent(this->style_);
        }
    }
    return *this->style_;
}

const Style& BaseText::getStyle() const {
    if (!this->style_) {
        const_cast<BaseText*>(this)->style_ = std::make_shared<Style>();
    }
    return *this->style_;
}

std::vector<const Text*> BaseText::stream() const {
    return Text::stream();
}

std::string BaseText::toString() const {
    return "BaseComponent{style=" + this->getStyle().asString() + ", siblings=" + std::to_string(this->siblings_.size()) + "}";
}

bool BaseText::equals(const BaseText& other) const {
    return Text::Serializer::toJsonTree(*this).dump() == Text::Serializer::toJsonTree(other).dump();
}

std::size_t BaseText::hashCode() const {
    return std::hash<std::string>{}(Text::Serializer::toJsonTree(*this).dump());
}

}
