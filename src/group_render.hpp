#pragma once

#include <memory>
#include <vector>

#include "animation/events.hpp"
#include "animation/march.hpp"
#include "render.hpp"

// Groups of units: their routes, their trails, themselves, and what they shoot at each other.
void draw_groups(SkCanvas& canvas, const Assets& assets, const animation::Scene& scene, double frame);

// What rules.hpp needs to know: about a kind of unit, and where land is. `land_of` is empty without a world.
animation::Body body_of(const std::string& unit);
animation::IsLand land_of(const Assets& assets);

// Where everyone in this group goes. It is made when it is first needed.
std::shared_ptr<const animation::March> march_of(const Assets& assets, const animation::Scene& scene, const animation::Group& group);
float group_size(const animation::Scene& scene, const animation::Group& group, double frame);  // see steady_size()
SkPoint goal_of(const animation::Scene& scene, const animation::Group& group);  // in map units
SkMatrix group_matrix(const animation::Scene& scene, double frame);  // from map units to the picture

// How something looks while it drives out of a military unit, or into one. `out` goes from 0 to 1. See March::shown().
inline float gate_opacity(float out) { return out >= 1 ? 1.0f : out <= 0 ? 0.0f : out * 2 < 1 ? out * 2 : 1.0f; }
inline float gate_size(float out) { return out >= 1 ? 1.0f : 0.55f + 0.45f * (out < 0 ? 0 : out); }
// 1 while something drives through its gates, 0 when nothing did for a while.
float base_is_busy(const Assets& assets, const animation::Scene& scene, const animation::Object& base, double frame);

// A box in the picture around everyone who is there at this moment. Empty if nobody is.
SkRect group_box(const Assets& assets, const animation::Scene& scene, const animation::Group& group, double frame);

// The group with a unit at this point of the picture, or 0. Not one that is locked.
int group_at(const Assets& assets, const animation::Scene& scene, double frame, SkPoint point);
