#pragma once

#include <vector>

#include "animation/ground.hpp"

// Lets a group drive once from beginning to end, and writes down where everyone is at every moment. After that,
// any moment can be looked up in any order. All lengths are in unit lengths, and 1 is the usual speed.
namespace animation {

// The way of one unit, from its first place to its last one.
struct Lane {
    std::vector<Spot> points;   // `step` apart
    std::vector<float> along;   // for every point: how far that is along the way of the group
    float step = 0.25f;
    int order = 0;              // the first ones do not wait for the ones after them
    Spot facing{1, 0};          // when it has arrived
    float place = 0;            // in the formation: how far in front of the leader

    float length() const { return step * static_cast<float>(points.size() - 1); }
    Spot at(float done) const;
    Spot direction(float done) const;  // has length 1
};

struct Footprint {
    Spot at, direction;
};

// Two units touch if this is below 1. It is an ellipse that also fits when one of them stands across.
float apart(const Footprint& a, const Footprint& b, float width);

struct Traffic {
    // `leading` is the unit that others have to wait for. The ones in front come first.
    Traffic(const std::vector<Lane>& lanes, float width, float way_length);

    float done(int unit, double time) const;  // how far along its lane
    double leader(double time) const;         // how far along the way of the group its leader is
    double arrives(int unit) const { return arrives_[static_cast<std::size_t>(unit)]; }
    int squeezed() const { return squeezed_; }  // 0 if everyone could always keep their distance
    double total() const { return total_; }   // when the last one has stopped

    void wait_until(double time) { total_ = total_ > time ? total_ : time; }

private:
    int squeezed_ = 0;
    double step_ = 0.1, total_ = 1;
    float speeding_up_ = 0.2f;
    std::vector<std::vector<float>> done_;  // for every unit, at every step
    std::vector<double> arrives_;
};

}  // namespace animation
