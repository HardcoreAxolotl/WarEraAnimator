#pragma once

#include "render.hpp"

// The dark boxes at the top of the picture that tell about a new war, a peace or an alliance.
void draw_announcements(SkCanvas& canvas, const Assets& assets, const animation::Scene& scene, double frame);
