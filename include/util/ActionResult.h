#pragma once

#include <string>

namespace util {

/**
 * ActionResult represents the result of an action in the game.
 * It indicates whether the action was successful and provides a result value.
 */
template<typename T>
class ActionResult {
public:
    enum class Status {
        SUCCESS,
        CONSUME,
        PASS
    };

    ActionResult(Status status, T result) : status_(status), result_(result) {}
    ActionResult(Status status) : status_(status), result_(T()) {}

    Status getStatus() const { return status_; }
    T getResult() const { return result_; }

    bool isSuccess() const { return status_ == Status::SUCCESS; }
    bool isConsume() const { return status_ == Status::CONSUME; }
    bool isPass() const { return status_ == Status::PASS; }

    static ActionResult<T> success(T result) {
        return ActionResult(Status::SUCCESS, result);
    }

    static ActionResult<T> consume(T result) {
        return ActionResult(Status::CONSUME, result);
    }

    static ActionResult<T> pass(T result) {
        return ActionResult(Status::PASS, result);
    }

private:
    Status status_;
    T result_;
};

} // namespace util
