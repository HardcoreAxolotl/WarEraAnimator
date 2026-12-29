#pragma once

#include <memory>
#include <vector>

#include "animation/march.hpp"
#include "render.hpp"

// Groups of units: their routes, their trails, themselves, and what they shoot at each other.
void draw_groups(SkCanvas& canvas, const Assets& assets, const animation::Scene& scene, double frame);

// Where everyone in this group goes. It is made when it is first needed.
std::shared_ptr<const animation::March> march_of(const Assets& assets, const animation::Scene& scene, const animation::Group& group);
float group_size(const animation::Scene& scene, const animation::Group& group, double frame);  // see steady_size()
std::vector<double> loss_frames(const animation::Scene& scene, const animation::Group& group);  // when its units are destroyed
SkPoint goal_of(const animation::Scene& scene, const animation::Group& group);  // in map units
SkMatrix group_matrix(const animation::Scene& scene, double frame);  // from map units to the picture

// The group with a unit at this point of the picture, or 0.
int group_at(const Assets& assets, const animation::Scene& scene, double frame, SkPoint point);
