#include "shake.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "group_render.hpp"
#include "map.hpp"
#include "render.hpp"
#include "units.hpp"

using animation::Group;
using animation::Object;
using animation::Scene;

SkVector shake_at(const Scene& scene, double frame) {
    if (scene.shake <= 0) return {0, 0};
    const double rate = scene.frames_per_second;
    const float unit = static_cast<float>(std::min(scene.width, scene.height)) / 720.0f;
    const SkRect picture = SkRect::MakeWH(static_cast<float>(scene.width), static_cast<float>(scene.height));
    double amount = 0;
    // `size` and `place` are those in the picture. What nobody sees does not shake anything.
    const auto add = [&](double since, float size, SkPoint place) {
        if (since < 0 || since >= 1 || !picture.makeOutset(size, size).contains(place.x(), place.y())) return;
        amount += std::pow(size / unit / 100.0, 1.5) * 9 * std::exp(-since / 0.2);
    };

    std::optional<SkMatrix> matrix;  // only made when something explodes
    const auto on_picture = [&] {
        if (!matrix) {
            matrix = still_map_matrix(scene, frame);
            matrix->preScale(1.0f / animation::map_units, 1.0f / animation::map_units);
        }
        return *matrix;
    };
    for (const Object& object : scene.objects) {
        const double since = (frame - object.start) / rate;
        if (object.shape != animation::Shape::unit || object.unit != "Explosion" || object.hidden || since < 0 || since >= 1 || !scene.on_board(object)) continue;
        const SkMatrix ground = on_the_ground(scene, object, frame);
        const float size = object.width * ground.mapVector(1, 0).length() * object_size(scene, object, frame) * on_picture().getScaleX();
        add(since, size, on_picture().mapPoint(ground.mapPoint({0, 0})));
    }
    for (const Group& group : scene.groups) {
        const bool bursts = group.after == animation::AfterArrival::explode;
        if ((group.losses <= 0 && !bursts) || !group.exists_at(frame)) continue;
        // Close enough: where the group is going to.
        const SkPoint place = goal_of(scene, group);
        const float size = group.length * group_size(scene, group, frame) * on_picture().getScaleX() * 1.25f;
        const SkPoint middle = on_picture().mapPoint(place);
        if (group.losses > 0) for (const double dies : loss_frames(scene, group)) add((frame - dies) / rate, size, middle);
        if (bursts) {
            const Object* path = scene.path_of(group.follows);
            const double since = (frame - (path ? path->path.arrive : group.arrive)) / rate;
            for (int i = 0; i < std::min(group.count, 8); ++i) add(since, size, middle);
        }
    }
    if (amount < 0.05) return {0, 0};
    const auto most = static_cast<float>(std::min(amount * scene.shake, 42.0)) * unit;
    const double step = std::floor(frame);
    return {(units::random_at(step * 1.7 + 0.3) - 0.5f) * most, (units::random_at(step * 2.9 + 7.1) - 0.5f) * most};
}
