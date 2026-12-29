#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "animation/scene.hpp"

// Adds up all sounds of the film. The same part of the film always gives the same numbers, however it is cut up.
namespace animation {

inline constexpr int sound_rate = 44100;  // moments per second. Each one has a number for the left and one for the right

using Samples = std::vector<float>;  // left, right, left, right...

// One sound at its place, with its file already read.
struct Clip {
    const Sound* sound = nullptr;
    std::shared_ptr<const Samples> samples;
};

// `first` and `count` are moments of the film.
Samples mix(const std::vector<Clip>& clips, double frames_per_second, std::int64_t first, std::int64_t count);

}  // namespace animation
