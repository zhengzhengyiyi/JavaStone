#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Resource {

// One entry of the startup task list shown on the splash screen.
struct StartupTask {
    enum class State { Pending, Running, Done };
    std::string name;
    State state = State::Pending;
};

class ResourceReloadMonitor {
public:
    virtual ~ResourceReloadMonitor() = default;

    virtual float getProgress() const = 0;
    virtual bool isPrepareStageComplete() const = 0;
    virtual bool isApplyStageComplete() const = 0;
    virtual void throwExceptions() = 0;

    // Startup task list for the splash screen; empty for plain monitors.
    virtual std::vector<StartupTask> getStartupTasks() const { return {}; }
};

class SimpleResourceReloadMonitor : public ResourceReloadMonitor {
public:
    using CompletionCallback = std::function<void()>;

    SimpleResourceReloadMonitor(CompletionCallback onApplyComplete = {});

    float getProgress() const override;
    bool isPrepareStageComplete() const override;
    bool isApplyStageComplete() const override;
    void throwExceptions() override;

    void setProgress(float progress);
    void setPrepareStageComplete(bool complete);
    void setApplyStageComplete(bool complete);

private:
    float progress_ = 0.0f;
    bool prepareStageComplete_ = false;
    bool applyStageComplete_ = false;
    CompletionCallback onApplyComplete_;
};

// Tracks the named startup tasks Minecraft performs while the splash
// screen is up (registry/datapack loading on a worker thread, GL init on
// the render thread). Completion fires once every registered task has
// ended, so the title screen appears exactly when loading finishes.
class StartupTaskMonitor : public ResourceReloadMonitor {
public:
    void addTask(std::string name);
    void beginTask(const std::string& name);
    void endTask(const std::string& name);

    float getProgress() const override;
    bool isPrepareStageComplete() const override;
    bool isApplyStageComplete() const override;
    void throwExceptions() override;
    std::vector<StartupTask> getStartupTasks() const override;

private:
    mutable std::mutex mutex_;
    std::vector<StartupTask> tasks_;
    std::size_t doneCount_ = 0;
    bool finished_ = false;
};

}
