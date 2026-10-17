#pragma once

#include <functional>
#include <memory>

namespace Resource {

class ResourceReloadMonitor {
public:
    virtual ~ResourceReloadMonitor() = default;

    virtual float getProgress() const = 0;
    virtual bool isPrepareStageComplete() const = 0;
    virtual bool isApplyStageComplete() const = 0;
    virtual void throwExceptions() = 0;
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

}
