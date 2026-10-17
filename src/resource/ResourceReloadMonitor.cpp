#include "resource/ResourceReloadMonitor.h"

namespace Resource {

SimpleResourceReloadMonitor::SimpleResourceReloadMonitor(CompletionCallback onApplyComplete)
    : onApplyComplete_(std::move(onApplyComplete)) {}

float SimpleResourceReloadMonitor::getProgress() const {
    return progress_;
}

bool SimpleResourceReloadMonitor::isPrepareStageComplete() const {
    return prepareStageComplete_;
}

bool SimpleResourceReloadMonitor::isApplyStageComplete() const {
    return applyStageComplete_;
}

void SimpleResourceReloadMonitor::throwExceptions() {
    // No exceptions to throw in this simple implementation
}

void SimpleResourceReloadMonitor::setProgress(float progress) {
    progress_ = progress;
}

void SimpleResourceReloadMonitor::setPrepareStageComplete(bool complete) {
    prepareStageComplete_ = complete;
}

void SimpleResourceReloadMonitor::setApplyStageComplete(bool complete) {
    applyStageComplete_ = complete;
    if (complete && onApplyComplete_) {
        onApplyComplete_();
    }
}

}
