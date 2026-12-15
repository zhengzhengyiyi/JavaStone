#pragma once

namespace client::item {

/**
 * Context passed to item tooltip builders. Mirrors
 * net.minecraft.client.item.TooltipContext: advanced mode (F3+H /
 * options.advancedItemTooltips) unlocks durability, item-id and NBT lines.
 */
class TooltipContext {
public:
    virtual ~TooltipContext() = default;
    virtual bool isAdvanced() const = 0;
};

/**
 * Java TooltipContext.Default enum (NORMAL / ADVANCED) — a context defined
 * solely by the advanced flag.
 */
class DefaultTooltipContext final : public TooltipContext {
public:
    explicit constexpr DefaultTooltipContext(bool advanced) : advanced_(advanced) {}
    bool isAdvanced() const override { return advanced_; }

private:
    bool advanced_;
};

inline const DefaultTooltipContext kTooltipContextNormal{false};
inline const DefaultTooltipContext kTooltipContextAdvanced{true};

// Maps GameOptions.advancedItemTooltips to the matching Default context.
inline const TooltipContext& tooltipContextFor(bool advancedItemTooltips) {
    return advancedItemTooltips ? static_cast<const TooltipContext&>(kTooltipContextAdvanced)
                                : static_cast<const TooltipContext&>(kTooltipContextNormal);
}

} // namespace client::item
