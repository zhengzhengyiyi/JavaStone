#include "util/Identifier.h"
#include <algorithm>
#include <cctype>

namespace util {

Identifier::Identifier(const std::string& id) {
    size_t colonPos = id.find(':');
    if (colonPos != std::string::npos) {
        namespace_ = id.substr(0, colonPos);
        path = id.substr(colonPos + 1);
    } else {
        namespace_ = "minecraft";
        path = id;
    }
}

Identifier::Identifier(const std::string& namespace_, const std::string& path)
    : namespace_(namespace_), path(path) {}

std::string Identifier::toString() const {
    return namespace_ + ":" + path;
}

std::shared_ptr<Identifier> Identifier::of(const std::string& id) {
    return std::make_shared<Identifier>(id);
}

std::shared_ptr<Identifier> Identifier::tryParse(const std::string& id) {
    // Basic validation - could be expanded
    if (id.empty()) return nullptr;
    return std::make_shared<Identifier>(id);
}

} // namespace util
