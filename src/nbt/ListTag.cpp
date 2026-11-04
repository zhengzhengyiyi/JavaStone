#include "nbt/ListTag.h"

namespace nbt {

std::shared_ptr<Tag> ListTag::copy() const {
    auto result = std::make_shared<ListTag>();
    for (const auto& tag : tags) {
        result->add(tag ? tag->copy() : nullptr);
    }
    return result;
}

bool ListTag::add(std::shared_ptr<Tag> tag) {
    if (!tag || tag->getType() == 0 || (elementType != 0 && tag->getType() != elementType)) {
        return false;
    }
    if (elementType == 0) {
        elementType = tag->getType();
    }
    tags.push_back(std::move(tag));
    return true;
}

bool ListTag::set(std::size_t index, std::shared_ptr<Tag> tag) {
    if (index >= tags.size() || !tag || tag->getType() != elementType) {
        return false;
    }
    tags[index] = std::move(tag);
    return true;
}

std::shared_ptr<Tag> ListTag::get(std::size_t index) const {
    return index < tags.size() ? tags[index] : nullptr;
}

} // namespace nbt