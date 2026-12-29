#include "animation/rules.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "animation/march.hpp"

namespace animation {

constexpr float degree = std::numbers::pi_v<float> / 180.0f;

static IsBad wrong_for(Domain domain, const IsLand& is_land) {
    if (!is_land || domain == Domain::air) return {};
    return [&is_land, on_land = domain == Domain::land](Spot spot) { return is_land(spot.x, spot.y) != on_land; };
}

bool stands_well(const IsBad& is_bad, const Footing& unit) {
    if (!is_bad) return true;
    const float c = std::cos(unit.heading * degree), s = std::sin(unit.heading * degree);
    const float along = unit.length * 0.5f, beside = unit.width * 0.5f;
    for (const auto& [x, y] : {Spot{0, 0}, Spot{along, 0}, Spot{-along, 0}, Spot{0, beside}, Spot{0, -beside}}) {
        if (is_bad({unit.x + x * c - y * s, unit.y + x * s + y * c})) return false;
    }
    return true;
}

bool can_stand(Domain domain, const IsLand& is_land, const Footing& unit) { return stands_well(wrong_for(domain, is_land), unit); }

std::optional<Spot> nearest_stand(Domain domain, const IsLand& is_land, Footing unit) {
    const IsBad is_bad = wrong_for(domain, is_land);
    const Spot wanted{unit.x, unit.y};
    if (stands_well(is_bad, unit)) return wanted;
    // Around it in circles that grow faster and faster.
    const float finest = std::max(0.12f * unit.length, 0.01f);
    for (float radius = finest; radius < 45 * map_units; radius += std::max(finest, radius * 0.03f)) {
        const int count = std::clamp(static_cast<int>(2 * std::numbers::pi_v<float> * radius / std::max(finest, radius * 0.03f)), 8, 240);
        std::optional<Spot> best;
        float closest = radius + 1;
        for (int i = 0; i < count; ++i) {
            const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(count);
            const auto fits = [&](float far) {
                unit.x = wanted.x + std::cos(angle) * far;
                unit.y = wanted.y + std::sin(angle) * far;
                return stands_well(is_bad, unit);
            };
            if (!fits(radius)) continue;
            float bad = 0, good = radius;  // and in this direction as close as possible
            for (int step = 0; step < 10; ++step) (fits((bad + good) / 2) ? good : bad) = (bad + good) / 2;
            if (good >= closest) continue;
            closest = good;
            best = Spot{wanted.x + std::cos(angle) * good, wanted.y + std::sin(angle) * good};
        }
        if (best) return best;
    }
    return std::nullopt;
}

std::vector<Run> wrong_runs(const IsBad& is_bad, const std::vector<Spot>& line, float step, float shortest) {
    std::vector<Run> runs;
    if (!is_bad) return runs;
    float so_far = 0;
    bool inside = false;
    const auto look = [&](Spot spot, float at) {
        const bool bad = is_bad(spot);
        if (bad && !inside) runs.push_back({at, at});
        if (bad) runs.back().to = at;
        inside = bad;
    };
    for (std::size_t i = 1; i < line.size(); ++i) {
        const float far = distance(line[i - 1], line[i]);
        const int steps = 1 + static_cast<int>(far / std::max(step, 1e-4f));
        for (int n = i == 1 ? 0 : 1; n <= steps; ++n) {
            const float part = static_cast<float>(n) / static_cast<float>(steps);
            look({std::lerp(line[i - 1].x, line[i].x, part), std::lerp(line[i - 1].y, line[i].y, part)}, so_far + far * part);
        }
        so_far += far;
    }
    std::erase_if(runs, [&](const Run& run) { return run.to - run.from < shortest; });
    return runs;
}

// ---------------------------------------------------------------- what is wrong in a film

// A rock in the sea, or a puddle: the unit is bigger than it, so nobody sees a mistake.
static bool is_speck(const IsBad& is_bad, Spot at, float length) {
    const float side = 0.35f * length;
    return !is_bad({at.x + side, at.y}) && !is_bad({at.x - side, at.y}) && !is_bad({at.x, at.y + side}) && !is_bad({at.x, at.y - side});
}

static const char* wrong_place(Domain domain) { return domain == Domain::land ? "in the water" : "on land"; }

// A single unit: also between its keys, but there only its middle counts.
static std::optional<Problem> look_at(const Scene& scene, const Object& object, const IsLand& is_land, const Body& body) {
    const IsBad is_bad = wrong_for(body.domain, is_land);
    const std::int32_t last = std::max(object.start, object.end < 0 ? scene.length : std::min(scene.length, object.end - 1));
    std::vector<std::int32_t> frames;
    const std::int32_t step = std::max(1, (last - object.start) / 200);
    for (std::int32_t frame = object.start; frame < last; frame += step) frames.push_back(frame);
    for (const Key& key : object.track(Property::position).keys) if (key.frame > object.start && key.frame < last) frames.push_back(key.frame);
    frames.push_back(last);
    std::ranges::sort(frames);
    const float size = object.width * (object.parent == 0 ? scene.map.things : 1.0f);
    for (const std::int32_t frame : frames) {
        if (scene.out_of_base(object, frame) <= 0) continue;
        const Scene::MapPlace here = scene.map_place(object, frame), soon = scene.map_place(object, frame + 1), before = scene.map_place(object, frame - 1);
        const bool moves = std::hypot(soon.x - here.x, soon.y - here.y) + std::hypot(here.x - before.x, here.y - before.y) > 0.002f * size;
        // A bit smaller than when it is placed, or rounding would make problems.
        const float part = moves ? 0.0f : 0.8f * here.scale;
        if (stands_well(is_bad, {here.x, here.y, here.heading, size * part, size * body.width * part})) continue;
        if (moves && is_speck(is_bad, {here.x, here.y}, size * here.scale)) continue;
        const int path = scene.path_of(object.follows) ? object.follows : 0;
        const std::string text = object.name + " is " + wrong_place(body.domain) + (path ? ", because its path goes there" : "");
        return Problem{object.id, path ? ProblemKind::on_its_path : ProblemKind::wrong_ground, body.domain, frame, path, text};
    }
    return std::nullopt;
}

static std::optional<Problem> look_at(const Scene& scene, const Group& original, const IsLand& is_land, const std::string& ground, Body body) {
    Group group = original;
    const std::optional<Route> route = route_of(scene, group);
    body.size = std::max(scene.map.things, 0.001f);
    const auto march = march_of(group, body, is_land, ground, route);
    if (march->is_cut_off()) {
        const std::string sea = body.domain == Domain::land ? "the sea is" : "land is";
        return Problem{group.id, ProblemKind::cut_off, body.domain, group.arrive, 0, group.name + " cannot get there: " + sea + " in the way"};
    }
    const IsBad is_bad = wrong_for(body.domain, is_land);
    const std::int32_t first = std::max(group.start, group.depart), last = std::max(first, group.end < 0 ? group.arrive : std::min(group.arrive, group.end - 1));
    constexpr int looks = 80;
    for (int i = 0; i <= looks; ++i) {
        const double frame = first + (last - first) * i / static_cast<double>(looks);
        for (int member = 0; member < group.count; ++member) {
            if (march->is_carried(member, frame) || march->shown(member, frame, body.size) <= 0) continue;
            const Stand stand = march->at(member, frame, body.size);
            if (!is_bad({stand.x, stand.y}) || march->is_on_bridge({stand.x, stand.y}) || is_speck(is_bad, {stand.x, stand.y}, group.length * body.size)) continue;
            const int path = route ? group.follows : 0;
            const std::string text = group.name + (group.count > 1 ? ": some are " : " is ") + wrong_place(body.domain) + (path ? ", because their path goes there" : "");
            return Problem{group.id, path ? ProblemKind::on_its_path : ProblemKind::wrong_ground, body.domain, static_cast<std::int32_t>(frame), path, text};
        }
    }
    return std::nullopt;
}

std::vector<Problem> problems(const Scene& scene, const IsLand& is_land, const std::string& ground, const BodyOf& body_of) {
    std::vector<Problem> found;
    if (!is_land) return found;
    for (const Object& object : scene.objects) {
        if (object.shape != Shape::unit || object.allow_anywhere || object.hidden || !scene.on_board(object)) continue;
        const Body body = body_of(object.unit);
        if (body.domain == Domain::air) continue;
        if (auto problem = look_at(scene, object, is_land, body)) found.push_back(std::move(*problem));
    }
    for (const Group& group : scene.groups) {
        if (group.allow_anywhere || group.hidden) continue;
        const Body body = body_of(group.unit);
        if (body.domain == Domain::air) continue;
        if (auto problem = look_at(scene, group, is_land, ground, body)) found.push_back(std::move(*problem));
    }
    return found;
}

void allow(Scene& scene, const std::vector<Problem>& problems) {
    for (const Problem& problem : problems) {
        if (Object* object = scene.find(problem.id)) object->allow_anywhere = true;
        if (Group* group = scene.find_group(problem.id)) group->allow_anywhere = true;
    }
}

// ---------------------------------------------------------------- paths

// Calls it for everyone who has to stay on their own kind of ground: the body, and the length in map units.
template <class Use>
static void for_followers(const Scene& scene, const Object& path, const BodyOf& body_of, Use&& use) {
    for (const Object& object : scene.objects) {
        if (object.shape == Shape::unit && object.follows == path.id && !object.allow_anywhere) use(body_of(object.unit), object.width * scene.map.things);
    }
    for (const Group& group : scene.groups) if (group.follows == path.id && !group.allow_anywhere) use(body_of(group.unit), group.length * scene.map.things);
}

std::optional<Domain> domain_of_path(const Scene& scene, const Object& path, const BodyOf& body_of) {
    std::optional<Domain> domain;
    if (scene.on_board(path)) for_followers(scene, path, body_of, [&](const Body& body, float) { if (body.domain != Domain::air) domain = body.domain; });
    return domain;
}

bool fix_path(Scene& scene, int id, const IsLand& is_land, const BodyOf& body_of) {
    Object* object = scene.find(id);
    if (!object || object->shape != Shape::path || object->path.points.size() < 2) return false;
    const std::optional<Domain> domain = domain_of_path(scene, *object, body_of);
    if (!domain) return true;
    float length = 0.01f;
    for_followers(scene, *object, body_of, [&](const Body& body, float size) { if (body.domain == *domain) length = std::max(length, size); });
    const IsBad is_bad = wrong_for(*domain, is_land);
    const std::int32_t frame = object->path.depart;
    std::vector<Spot> stops;
    for (const Value& point : object->path.points) {
        const Value place = scene.from_object(*object, point, frame);
        stops.push_back({place[0], place[1]});
    }
    if (object->path.closed) stops.push_back(stops.front());
    const std::vector<Spot> way = find_way(is_bad, stops, length, length);
    if (!wrong_runs(is_bad, way, 0.1f * length, 0.5f * length).empty()) return false;

    const Path before = object->path;
    const auto use = [&](const std::vector<Spot>& line) {
        object->path.points.clear();
        for (const Spot& spot : line) {
            const auto point = scene.to_object(*object, {spot.x, spot.y}, frame);
            if (!point) return false;
            object->path.points.push_back(*point);
        }
        if (object->path.closed) object->path.points.pop_back();
        std::vector<Spot> drawn;
        const auto curve = curve_of(object->path);
        for (int i = 0; i <= 600; ++i) {
            const Value place = scene.from_object(*object, curve->at(i / 600.0), frame);
            drawn.push_back({place[0], place[1]});
        }
        return wrong_runs(is_bad, drawn, 0.1f * length, 0.3f * length).empty();
    };
    // A round line swings out at the corners. More points keep it closer to the way, and sharp corners always work.
    if (use(way)) return true;
    for (const float step : {4.0f, 2.0f}) {
        std::vector<Spot> more{way.front()};
        for (std::size_t i = 1; i < way.size(); ++i) {
            const int parts = std::clamp(static_cast<int>(distance(way[i - 1], way[i]) / (step * length)), 1, 12);
            for (int n = 1; n <= parts; ++n) {
                const float part = static_cast<float>(n) / static_cast<float>(parts);
                more.push_back({std::lerp(way[i - 1].x, way[i].x, part), std::lerp(way[i - 1].y, way[i].y, part)});
            }
        }
        if (use(more)) return true;
    }
    object->path.rounded = false;
    if (use(way)) return true;
    object->path = before;
    return false;
}

}  // namespace animation
