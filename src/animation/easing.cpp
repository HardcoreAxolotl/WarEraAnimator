#include "animation/easing.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace animation {
namespace {

float back_in(float t) {
    constexpr float overshoot = 1.70158f;
    return t * t * ((overshoot + 1.0f) * t - overshoot);
}

float elastic_out(float t) {
    return std::exp2(-10.0f * t) * std::sin((10.0f * t - 0.75f) * 2.0f * std::numbers::pi_v<float> / 3.0f) + 1.0f;
}

float bounce_out(float t) {
    constexpr float strength = 7.5625f;
    constexpr float width = 2.75f;
    if (t < 1.0f / width) return strength * t * t;
    if (t < 2.0f / width) {
        t -= 1.5f / width;
        return strength * t * t + 0.75f;
    }
    if (t < 2.5f / width) {
        t -= 2.25f / width;
        return strength * t * t + 0.9375f;
    }
    t -= 2.625f / width;
    return strength * t * t + 0.984375f;
}

// One coordinate of a cubic curve that goes from 0 to 1.
float cubic(float first, float second, float t) {
    const float rest = 1.0f - t;
    return 3.0f * rest * rest * t * first + 3.0f * rest * t * t * second + t * t * t;
}

float custom_curve(const std::array<float, 4>& handles, float x) {
    const float x1 = std::clamp(handles[0], 0.0f, 1.0f);
    const float x2 = std::clamp(handles[2], 0.0f, 1.0f);
    // With both x in 0..1 the curve only moves right, so halving the range always finds x.
    float low = 0.0f;
    float high = 1.0f;
    for (int i = 0; i < 24; ++i) {
        const float middle = (low + high) / 2.0f;
        (cubic(x1, x2, middle) < x ? low : high) = middle;
    }
    return cubic(handles[1], handles[3], (low + high) / 2.0f);
}

}  // namespace

float Ease::operator()(float t) const {
    // Exact at both ends, whatever the formula in between rounds to.
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;

    const float rest = 1.0f - t;
    switch (kind) {
        case EaseKind::linear: return t;
        case EaseKind::hold: return 0.0f;
        case EaseKind::ease_in: return t * t * t;
        case EaseKind::ease_out: return 1.0f - rest * rest * rest;
        case EaseKind::ease_in_out: return t < 0.5f ? 4.0f * t * t * t : 1.0f - 4.0f * rest * rest * rest;
        case EaseKind::back_in: return back_in(t);
        case EaseKind::back_out: return 1.0f - back_in(rest);
        case EaseKind::elastic_out: return elastic_out(t);
        case EaseKind::bounce_out: return bounce_out(t);
        case EaseKind::custom: return custom_curve(handles, t);
        case EaseKind::count: break;
    }
    return t;
}

}  // namespace animation
