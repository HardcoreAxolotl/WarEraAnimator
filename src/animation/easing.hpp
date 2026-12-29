#pragma once

#include <array>

namespace animation {

enum class EaseKind {
    linear,
    hold,
    ease_in,
    ease_out,
    ease_in_out,
    back_in,
    back_out,
    elastic_out,
    bounce_out,
    custom,
    count,
};

// Shown in the editor, in the same order as EaseKind.
inline constexpr std::array<const char*, static_cast<int>(EaseKind::count)> ease_names{
    "Linear", "Hold", "Ease in", "Ease out", "Ease in and out",
    "Back in", "Back out", "Elastic", "Bounce", "Custom curve",
};

// Turns steady progress (0 to 1) into progress that speeds up, slows down, overshoots...
struct Ease {
    EaseKind kind = EaseKind::ease_in_out;
    // The two handles (x1, y1, x2, y2) of the custom curve, like cubic-bezier() in CSS.
    std::array<float, 4> handles{0.4f, 0.0f, 0.2f, 1.0f};

    float operator()(float progress) const;
    bool operator==(const Ease&) const = default;
};

}  // namespace animation
