#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace server::command { class StringReader; }
namespace server::command { class CommandSyntaxException; }

namespace predicate {

/**
 * Inclusive numeric range with optional bounds. Mirrors
 * net.minecraft.predicate.NumberRange: `min..max`, `..max`, `min..` and a
 * bare value (=exactly) all parse; a dummy range (no bounds) tests true.
 */
template <typename T>
class NumberRange {
public:
    NumberRange() = default;
    NumberRange(std::optional<T> min, std::optional<T> max)
        : min_(min), max_(max) {}

    std::optional<T> getMin() const { return min_; }
    std::optional<T> getMax() const { return max_; }
    bool isDummy() const { return !min_.has_value() && !max_.has_value(); }

protected:
    std::optional<T> min_;
    std::optional<T> max_;
};

/** Java NumberRange.IntRange. */
class IntRange : public NumberRange<std::int32_t> {
public:
    static const IntRange& any();

    static IntRange exactly(std::int32_t value) { return {value, value}; }
    static IntRange atLeast(std::int32_t value) { return {value, std::nullopt}; }

    bool test(std::int32_t value) const {
        if (min_.has_value() && *min_ > value) return false;
        return !max_.has_value() || *max_ >= value;
    }

    // Java IntRange.parse(reader) / fromStringReader(reader, converter).
    static IntRange parse(server::command::StringReader& reader,
                          const std::function<std::int32_t(std::int32_t)>& converter = {});

private:
    IntRange() = default;
    IntRange(std::optional<std::int32_t> min, std::optional<std::int32_t> max)
        : NumberRange(min, max) {}
};

/** Java NumberRange.FloatRange. */
class FloatRange : public NumberRange<float> {
public:
    static const FloatRange& any();

    static FloatRange atLeast(float value) { return {value, std::nullopt}; }

    bool test(float value) const {
        if (min_.has_value() && *min_ > value) return false;
        return !max_.has_value() || !(*max_ < value);
    }

    // Java FloatRange.testSqrt: compares squared bounds against a squared
    // distance (entity.squaredDistanceTo).
    bool testSqrt(double squaredDistance) const {
        const double minSq = min_.has_value()
            ? static_cast<double>(*min_) * *min_ : -1.0;
        const double maxSq = max_.has_value()
            ? static_cast<double>(*max_) * *max_ : -1.0;
        if (min_.has_value() && minSq > squaredDistance) return false;
        return !max_.has_value() || !(maxSq < squaredDistance);
    }

    static FloatRange parse(server::command::StringReader& reader,
                            const std::function<float(float)>& mapper = {});

private:
    FloatRange() = default;
    FloatRange(std::optional<float> min, std::optional<float> max)
        : NumberRange(min, max) {}
};

} // namespace predicate
