#pragma once

#include "animation/scene.hpp"
#include "include/core/SkPoint.h"

// How far explosions push the board aside at this frame, in pixels of the picture. The UI layer stays still.
SkVector shake_at(const animation::Scene& scene, double frame);
