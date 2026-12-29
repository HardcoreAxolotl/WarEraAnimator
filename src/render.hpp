#pragma once

#include <array>
#include <map>
#include <memory>
#include <string>

#include "animation/mix.hpp"
#include "animation/scene.hpp"
#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPoint.h"
#include "include/core/SkTypeface.h"
#include "map_art.hpp"
#include "warera/world.hpp"

// What drawing needs besides the scene. Nothing in here changes while drawing, so threads can share it.
struct Assets {
    sk_sp<SkTypeface> typeface;
    std::shared_ptr<const MapArt> art;           // for the map
    std::shared_ptr<const warera::World> world;  // may be empty: then there is no map
    // By the name of the file, like the images. Drawing does not need them, but the export does.
    std::shared_ptr<const std::map<std::string, std::shared_ptr<const animation::Samples>>> sounds = std::make_shared<const std::map<std::string, std::shared_ptr<const animation::Samples>>>();
    // For image and player objects: by the name of the file, or the address of the player's picture.
    std::shared_ptr<const std::map<std::string, sk_sp<SkImage>>> pictures = std::make_shared<const std::map<std::string, sk_sp<SkImage>>>();
};

// The whole film: the same scene and frame always give the same picture.
void draw_scene(SkCanvas& canvas, const Assets& assets, const animation::Scene& scene, double frame);

// From the object's own coordinates (its middle is 0, 0) to the picture, through all its parents.
SkMatrix world_matrix(const animation::Scene& scene, const animation::Object& object, double frame);

// From the coordinates that the object's position is measured in: its parent's, the map's, or the picture's.
SkMatrix parent_matrix(const animation::Scene& scene, const animation::Object& object, double frame);

// From the object's own coordinates to those of the board, so without the camera. And how much bigger it is drawn there.
SkMatrix on_the_ground(const animation::Scene& scene, const animation::Object& object, double frame);
float object_size(const animation::Scene& scene, const animation::Object& object, double frame);

// The place and shape of an object at this moment, also on a path.
animation::Pose scene_pose(const animation::Scene& scene, const animation::Object& object, double frame);

// The front object at this point of the picture, or 0. Not one that is locked.
int object_at(const sk_sp<SkTypeface>& typeface, const animation::Scene& scene, double frame, SkPoint point);

// The corners of the box around an object, in the picture.
std::array<SkPoint, 4> object_corners(const sk_sp<SkTypeface>& typeface, const animation::Scene& scene,
                                      const animation::Object& object, double frame);
