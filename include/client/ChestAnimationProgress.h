#pragma once

#include <algorithm>

namespace client {

/**
 * ChestAnimationProgress tracks the animation progress of a chest opening/closing.
 */
class ChestAnimationProgress {
public:
    ChestAnimationProgress() : progress_(0.0f), isOpen_(false) {}

    float getProgress() const { return progress_; }
    bool isOpen() const { return isOpen_; }

    void setProgress(float progress) { progress_ = progress; }
    void setOpen(bool open) { isOpen_ = open; }
    void update(float delta) {
        if (isOpen_ && progress_ < 1.0f) {
            progress_ = std::min(1.0f, progress_ + delta);
        } else if (!isOpen_ && progress_ > 0.0f) {
            progress_ = std::max(0.0f, progress_ - delta);
        }
    }

private:
    float progress_;
    bool isOpen_;
};

} // namespace client
