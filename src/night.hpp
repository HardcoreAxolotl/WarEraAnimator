#pragma once

#include "animation/scene.hpp"
#include "include/core/SkCanvas.h"
#include "render.hpp"

// The dark side of the world with the lights of its cities. Drawn over the map, and under everything on it.
void draw_night(SkCanvas& canvas, const Assets& assets, const animation::Scene& scene, double frame);

// Which day it is, for a film that shows real history. Part of the screen.
void draw_calendar(SkCanvas& canvas, const Assets& assets, const animation::Scene& scene, double frame);
