#pragma once

#include <vector>
#include <unordered_map>
#include <string>

namespace util {

/**
 * IdList manages a list of items with integer IDs.
 */
template<typename T>
class IdList {
public:
    IdList() : nextId_(0) {}

    int add(T item, const std::string& id) {
        int idNum = nextId_++;
        items_.push_back(item);
        idMap_[id] = idNum;
        return idNum;
    }

    T get(int id) const {
        if (id >= 0 && id < (int)items_.size()) {
            return items_[id];
        }
        return T();
    }

    int getId(const std::string& id) const {
        auto it = idMap_.find(id);
        if (it != idMap_.end()) {
            return it->second;
        }
        return -1;
    }

    int size() const {
        return items_.size();
    }

    bool isEmpty() const {
        return items_.empty();
    }

    void clear() {
        items_.clear();
        idMap_.clear();
        nextId_ = 0;
    }

private:
    std::vector<T> items_;
    std::unordered_map<std::string, int> idMap_;
    int nextId_;
};

} // namespace util
