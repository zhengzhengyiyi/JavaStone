#pragma once

#include <functional>
#include <optional>

namespace server::command { class StringReader; }

namespace server::command {

/**
 * Float range used by selector rotation options (x_rotation/y_rotation).
 * Mirrors net.minecraft.command.FloatRangeArgument: nullable min/max with
 * the same '..' syntax as NumberRange but float values and an arbitrary
 * transform applied to each bound (Java passes MathHelper::wrapDegrees).
 */
class FloatRangeArgument {
public:
    // Java FloatRangeArgument.ANY — identity-compared by the reader.
    static const FloatRangeArgument& any();

    FloatRangeArgument(std::optional<float> min, std::optional<float> max)
        : min_(min), max_(max) {}

    std::optional<float> getMin() const { return min_; }
    std::optional<float> getMax() const { return max_; }

    // Java FloatRangeArgument.parse(reader, allowFloats, transform).
    // allowFloats=false rejects a '.' inside a bound (ints only); the
    // transform maps each parsed bound (e.g. wrapDegrees).
    static FloatRangeArgument parse(
        StringReader& reader, bool allowFloats,
        const std::function<float(float)>& transform = {});

private:
    std::optional<float> min_;
    std::optional<float> max_;
};

} // namespace server::command
