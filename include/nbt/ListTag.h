#pragma once

#include "nbt/Tag.h"
#include <vector>

namespace nbt {

class ListTag : public Tag {
public:
    int getType() const override { return 9; }
    std::shared_ptr<Tag> copy() const override;

    bool add(std::shared_ptr<Tag> tag);
    bool set(std::size_t index, std::shared_ptr<Tag> tag);
    std::shared_ptr<Tag> get(std::size_t index) const;
    std::size_t size() const { return tags.size(); }
    bool isEmpty() const { return tags.empty(); }
    int getElementType() const { return elementType; }

private:
    std::vector<std::shared_ptr<Tag>> tags;
    int elementType = 0;
};

} // namespace nbt