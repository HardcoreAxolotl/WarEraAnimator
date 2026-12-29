#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "animation/track.hpp"

// A way that other things can follow, and a graph that says how fast they are on it.
// Things that follow no path simply slide from one position key to the next.
namespace animation {

// A point of the speed graph. Time goes from 0 (they leave) to 1 (they arrive). Speeds only count compared to
// each other: the end of the path is always reached in time.
struct SpeedPoint {
    float time = 0;
    float speed = 1;

    bool operator==(const SpeedPoint&) const = default;
};

struct SpeedGraph {
    std::vector<SpeedPoint> points{{0, 1}, {1, 1}};  // sorted by time

    float speed_at(double time) const;
    double distance_at(double time) const;  // how much of the path is done, from 0 to 1
    void sort();

    bool operator==(const SpeedGraph&) const = default;
};

enum class PathLine { hidden, solid, dashed, progress, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(PathLine::count)> path_line_names{
    "Hidden", "Solid", "Dashed", "Dashed, then solid",
};

struct Path {
    std::vector<Value> points;  // measured from the position of the path's object
    bool rounded = true;
    bool closed = false;
    std::int32_t depart = 0, arrive = 90;
    AfterLast after = AfterLast::stay;  // stay, loop or ping_pong
    SpeedGraph speed;
    PathLine line = PathLine::hidden;  // in the film. In the editor you always see it
    // The ids of military units, or 0. Whatever travels on it comes out of the first one, and vanishes in the other.
    int from_base = 0, to_base = 0;

    double progress(double frame) const;  // where on the path one is, from 0 to 1
    bool goes_back(double frame) const;   // on its way back, with ping_pong

    bool operator==(const Path&) const = default;
};

// The path as a smooth line. `part` goes from 0 to 1, and the same step is the same distance everywhere.
class Curve {
public:
    explicit Curve(const Path& path);
    Value at(double part) const;
    float heading(double part) const;  // degrees
    double length() const { return length_; }

private:
    std::vector<Value> points_;  // all at the same distance from each other
    double length_ = 0;
};

// Remembers the ones that were used last. Any thread may ask.
std::shared_ptr<const Curve> curve_of(const Path& path);

}  // namespace animation
