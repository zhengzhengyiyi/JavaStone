#pragma once

#include <memory>
#include <string>

namespace nbt {

class Tag {
public:
    virtual ~Tag() = default;
    virtual int getType() const = 0;
    virtual std::shared_ptr<Tag> copy() const = 0;
};

} // namespace nbt
