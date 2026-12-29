#pragma once

#include <array>
#include <cstdint>
#include <list>

#include "animation/easing.hpp"

namespace animation {

// Room for the biggest property (a colour). Smaller ones leave the rest at 0.
using Value = std::array<float, 4>;

struct Key {
    std::int32_t frame = 0;
    Value value{};
    Ease ease;         // how to travel from this key to the next one
    float arc = 0.0f;  // position only: bends the way to the next key. 0 is a straight line

    bool operator==(const Key&) const = default;
};

// What a track does after its last key.
enum class AfterLast { stay, loop, ping_pong, keep_going, count };

inline constexpr std::array<const char*, static_cast<int>(AfterLast::count)> after_last_names{
    "Stay", "Loop", "Back and forth", "Loop and add up",
};

// One property of one object over time.
struct Track {
    Value base{};  // the value while there are no keys

    // Sorted by frame. A list and not a vector: the timeline recognises a key by its address,
    // so keys must stay in place in memory while others are added, removed or sorted.
    std::list<Key> keys;
    AfterLast after_last = AfterLast::stay;

    Value at(double frame) const;

    Key* key_at(std::int32_t frame);
    Key& set_key(std::int32_t frame, const Value& value);  // changes the key on this frame or adds one
    void remove_key(std::int32_t frame);
    void set(std::int32_t frame, const Value& value);  // a key if the track has keys, otherwise the base
    void sort();

    bool operator==(const Track&) const = default;
};

}  // namespace animation
