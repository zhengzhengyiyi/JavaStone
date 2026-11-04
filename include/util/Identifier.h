#pragma once

#include <string>
#include <memory>

namespace util {

class Identifier {
private:
    std::string namespace_;
    std::string path;

public:
    Identifier(const std::string& id);
    Identifier(const std::string& namespace_, const std::string& path);

    std::string getNamespace() const { return namespace_; }
    std::string getPath() const { return path; }
    std::string toString() const;

    static std::shared_ptr<Identifier> of(const std::string& id);
    static std::shared_ptr<Identifier> tryParse(const std::string& id);
};

} // namespace util
