#pragma once

#include "util/text/Text.h"

#include <memory>
#include <string>
#include <vector>

namespace Texts {

class BaseText : public Text {
public:
    BaseText() = default;
    ~BaseText() override = default;

    Text& append(const std::string& text);
    Text& append(const Text& text);
    Text& append(Text::Ptr text);
    const std::vector<Text::Ptr>& getSiblings() const;
    Text& setStyle(const Style& style) override;
    Style& getStyle();
    const Style& getStyle() const;

    std::vector<const Text*> stream() const override;
    std::string toString() const;
    bool equals(const BaseText& other) const;
    std::size_t hashCode() const;
};

}
