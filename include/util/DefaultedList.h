#pragma once

#include <vector>
#include <algorithm>

namespace util {

/**
 * DefaultedList is a list that has a default value and allows filling.
 */
template<typename T>
class DefaultedList {
public:
    DefaultedList(T defaultValue) : defaultValue_(defaultValue) {}

    void add(T value) {
        list_.push_back(value);
    }

    void set(int index, T value) {
        if (index >= 0 && index < (int)list_.size()) {
            list_[index] = value;
        }
    }

    T get(int index) const {
        if (index >= 0 && index < (int)list_.size()) {
            return list_[index];
        }
        return defaultValue_;
    }

    int size() const {
        return list_.size();
    }

    void resize(int size) {
        list_.resize(size, defaultValue_);
    }

    void clear() {
        list_.clear();
    }

    void fill(T value) {
        std::fill(list_.begin(), list_.end(), value);
    }

    bool isEmpty() const {
        return list_.empty();
    }

    T& operator[](int index) {
        return list_[index];
    }

    const T& operator[](int index) const {
        return list_[index];
    }

    typename std::vector<T>::iterator begin() { return list_.begin(); }
    typename std::vector<T>::iterator end() { return list_.end(); }
    typename std::vector<T>::const_iterator begin() const { return list_.begin(); }
    typename std::vector<T>::const_iterator end() const { return list_.end(); }

private:
    T defaultValue_;
    std::vector<T> list_;
};

} // namespace util
