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

void StartupTaskMonitor::addTask(std::string name) {
    std::lock_guard<std::mutex> lock(mutex_);
    tasks_.push_back({std::move(name), StartupTask::State::Pending});
}

void StartupTaskMonitor::beginTask(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& task : tasks_) {
        if (task.name == name && task.state == StartupTask::State::Pending) {
            task.state = StartupTask::State::Running;
            break;
        }
    }
}

void StartupTaskMonitor::endTask(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& task : tasks_) {
        if (task.name == name && task.state == StartupTask::State::Running) {
            task.state = StartupTask::State::Done;
            ++doneCount_;
            break;
        }
    }
    if (!tasks_.empty() && doneCount_ >= tasks_.size()) finished_ = true;
}

float StartupTaskMonitor::getProgress() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (tasks_.empty()) return finished_ ? 1.0f : 0.0f;
    return static_cast<float>(doneCount_) / static_cast<float>(tasks_.size());
}

bool StartupTaskMonitor::isPrepareStageComplete() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return finished_;
}

bool StartupTaskMonitor::isApplyStageComplete() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return finished_;
}

void StartupTaskMonitor::throwExceptions() {}

std::vector<StartupTask> StartupTaskMonitor::getStartupTasks() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return tasks_;
}

}
