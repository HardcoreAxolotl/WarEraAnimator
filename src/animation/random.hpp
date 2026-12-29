#pragma once

#include <cmath>

namespace animation {

// Looks random, but the same number always gives the same answer, from 0 to 1.
inline float random_at(double number) {
    const double s = std::sin(number * 127.1 + 311.7) * 43758.5453;
    return static_cast<float>(s - std::floor(s));
}
inline float random_at(int a, int b, int c = 0) { return random_at(a * 17.31 + b * 3.77 + c * 91.13); }

}  // namespace animation
