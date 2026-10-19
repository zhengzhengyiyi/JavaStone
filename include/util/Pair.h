#pragma once

#include <utility>

namespace util {

/**
 * Pair is a simple container for two values.
 */
template<typename L, typename R>
class Pair {
public:
    Pair() : left_(L()), right_(R()) {}
    Pair(L left, R right) : left_(left), right_(right) {}

    L getLeft() const { return left_; }
    R getRight() const { return right_; }

    void setLeft(L left) { left_ = left; }
    void setRight(R right) { right_ = right; }

    bool operator==(const Pair& other) const {
        return left_ == other.left_ && right_ == other.right_;
    }

    bool operator!=(const Pair& other) const {
        return !(*this == other);
    }

private:
    L left_;
    R right_;
};

} // namespace util
