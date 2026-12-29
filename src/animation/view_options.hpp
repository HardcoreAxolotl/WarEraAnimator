#pragma once

#include "animation/scene.hpp"

namespace animation {

// Things that can be left out of the picture to make it quicker. They belong to the editor and not to the film.
struct ViewOptions {
    bool clouds = true, night = true, city_lights = true, trails = true, shaking = true, buildings = true, names = true, sea_lines = true, damage_numbers = true;
    bool operator==(const ViewOptions&) const = default;
};

// The same film without them. Nothing is switched on that the film itself does not have.
inline Scene leave_out(Scene scene, const ViewOptions& options) {
    if (options == ViewOptions{}) return scene;
    MapLayer& map = scene.map;
    map.clouds &= options.clouds;
    map.night.on &= options.night;
    map.night.lights &= options.city_lights;
    map.details &= options.buildings;
    map.sea_lines &= options.sea_lines;
    if (!options.names) map.country_names = map.region_names = false;
    if (!options.shaking) scene.shake = 0;
    for (Object& object : scene.objects) object.trail &= options.trails;
    for (Group& group : scene.groups) {
        group.trails &= options.trails;
        group.numbers &= options.damage_numbers;
    }
    return scene;
}

}  // namespace animation
