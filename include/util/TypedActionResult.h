#pragma once

#include "util/ActionResult.h"

namespace util {

/**
 * TypedActionResult is a type-safe ActionResult.
 */
template<typename T>
class TypedActionResult : public ActionResult<T> {
public:
    TypedActionResult(typename ActionResult<T>::Status status, T result)
        : ActionResult<T>(status, result) {}

    static TypedActionResult<T> success(T result) {
        return TypedActionResult(ActionResult<T>::Status::SUCCESS, result);
    }

    static TypedActionResult<T> consume(T result) {
        return TypedActionResult(ActionResult<T>::Status::CONSUME, result);
    }

    static TypedActionResult<T> pass(T result) {
        return TypedActionResult(ActionResult<T>::Status::PASS, result);
    }
};

} // namespace util
