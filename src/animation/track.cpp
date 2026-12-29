#include "animation/track.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace animation {
namespace {

Value between(const Key& from, const Key& to, double frame) {
    const auto length = static_cast<double>(to.frame - from.frame);
    const float t = from.ease(static_cast<float>((frame - from.frame) / length));

    Value result;
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = std::lerp(from.value[i], to.value[i], t);

    if (from.arc != 0.0f) {
        // Push sideways from the straight line, the most in the middle.
        const float dx = to.value[0] - from.value[0];
        const float dy = to.value[1] - from.value[1];
        const float push = 4.0f * t * (1.0f - t) * from.arc;
        result[0] += dy * push;
        result[1] -= dx * push;
    }
    return result;
}

}  // namespace

Value Track::at(double frame) const {
    if (keys.empty()) return base;
    const Key& first = keys.front();
    const Key& last = keys.back();
    if (frame <= first.frame) return first.value;

    double rounds = 0.0;
    if (frame >= last.frame) {
        const double length = last.frame - first.frame;
        if (after_last == AfterLast::stay || length <= 0.0) return last.value;

        const double passed = frame - first.frame;
        rounds = std::floor(passed / length);
        double rest = passed - rounds * length;
        if (after_last == AfterLast::ping_pong && std::fmod(rounds, 2.0) == 1.0) rest = length - rest;
        frame = first.frame + rest;
    }

    // The first key after this frame. There is none only when going back and forth, at the far end.
    const auto next = std::ranges::find_if(keys, [frame](const Key& key) { return key.frame > frame; });
    Value result = next == keys.end() ? last.value : between(*std::prev(next), *next, frame);

    if (after_last == AfterLast::keep_going) {
        for (std::size_t i = 0; i < result.size(); ++i) {
            result[i] += static_cast<float>(rounds) * (last.value[i] - first.value[i]);
        }
    }
    return result;
}

Key* Track::key_at(std::int32_t frame) {
    const auto found = std::ranges::find(keys, frame, &Key::frame);
    return found == keys.end() ? nullptr : &*found;
}

Key& Track::set_key(std::int32_t frame, const Value& value) {
    if (Key* key = key_at(frame)) {
        key->value = value;
        return *key;
    }
    const auto next = std::ranges::find_if(keys, [frame](const Key& key) { return key.frame > frame; });
    return *keys.insert(next, Key{.frame = frame, .value = value, .ease = {}});
}

void Track::remove_key(std::int32_t frame) {
    if (keys.size() == 1 && keys.front().frame == frame) base = keys.front().value;  // or the object would jump
    std::erase_if(keys, [frame](const Key& key) { return key.frame == frame; });
}

void Track::set(std::int32_t frame, const Value& value) {
    if (keys.empty()) base = value;
    else set_key(frame, value);
}

void Track::sort() {
    keys.sort([](const Key& a, const Key& b) { return a.frame < b.frame; });
}

}  // namespace animation
