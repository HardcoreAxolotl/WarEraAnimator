#include "animation/scene.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <ranges>
#include <utility>

namespace animation {
namespace {

constexpr float pi = std::numbers::pi_v<float>;

// A random number from -1 to 1 that depends only on its inputs.
float random_value(std::int64_t step, std::uint32_t seed) {
    std::uint32_t hash = static_cast<std::uint32_t>(step) * 0x9E3779B1u ^ seed * 0x85EBCA77u;
    hash = (hash ^ hash >> 15) * 0x2C1B3C6Du;
    hash = (hash ^ hash >> 12) * 0x297A2D39u;
    hash ^= hash >> 15;
    return static_cast<float>(hash) / 4294967295.0f * 2.0f - 1.0f;
}

float smooth_random(double time, std::uint32_t seed) {
    const double step = std::floor(time);
    const auto t = static_cast<float>(time - step);
    const auto whole = static_cast<std::int64_t>(step);
    return std::lerp(random_value(whole, seed), random_value(whole + 1, seed), t * t * (3.0f - 2.0f * t));
}

void apply(const Motion& motion, double seconds, Pose& pose) {
    for (int i = 0; i < info(motion.property).components; ++i) {
        float wave = 0.0f;
        switch (motion.kind) {
            case MotionKind::swing:
                // Keep only the part of the swing it is in: sin() of a big float is not exact.
                wave = std::sin(2.0f * pi * static_cast<float>(std::fmod(seconds * motion.speed + motion.offset, 1.0)));
                break;
            case MotionKind::wiggle: {
                const auto seed = static_cast<std::uint32_t>(std::lround(motion.offset * 1000.0f)) * 131u +
                                  static_cast<std::uint32_t>(motion.property) * 17u + static_cast<std::uint32_t>(i);
                wave = smooth_random(seconds * motion.speed, seed);
                break;
            }
            case MotionKind::drift: wave = static_cast<float>(seconds); break;
            case MotionKind::count: break;
        }
        pose[motion.property][i] += motion.amount[i] * wave;
    }
}

// An exit rules until the next entrance starts, and an entrance has no say
// about the time before an earlier exit is done. So "in, out, in" just works.
bool is_active(const Effect& effect, const std::list<Effect>& effects, double frame) {
    const EffectRole role = info(effect.kind).role;
    if (role == EffectRole::accent) return frame > effect.start && frame < effect.end;

    return std::ranges::none_of(effects, [&](const Effect& other) {
        const EffectRole other_role = info(other.kind).role;
        if (role == EffectRole::exit) {
            return other_role == EffectRole::entrance && other.start > effect.start && frame >= other.start;
        }
        return other_role == EffectRole::exit && other.start < effect.start &&
               frame < std::min(other.end, effect.start);
    });
}

void apply(const Effect& effect, double frame, Pose& pose) {
    const int length = std::max(1, effect.end - effect.start);
    const float t = effect.ease(static_cast<float>(std::clamp((frame - effect.start) / length, 0.0, 1.0)));
    const float away = info(effect.kind).role == EffectRole::entrance ? 1.0f - t : t;  // 1: completely gone

    Value& position = pose[Property::position];
    Value& scale = pose[Property::scale];
    const float direction = effect.direction * pi / 180.0f;

    const auto move = [&](float distance) {
        position[0] += std::cos(direction) * distance;
        position[1] += std::sin(direction) * distance;
    };
    const auto resize = [&](float factor) {
        scale[0] *= factor;
        scale[1] *= factor;
    };

    switch (effect.kind) {
        case EffectKind::fade_in:
        case EffectKind::fade_out: pose[Property::opacity][0] *= 1.0f - away; break;
        case EffectKind::slide_in:
        case EffectKind::slide_out: move(effect.amount * away); break;
        case EffectKind::grow_in:
        case EffectKind::grow_out: resize(1.0f - away); break;
        case EffectKind::spin_in:
        case EffectKind::spin_out: pose[Property::rotation][0] += effect.amount * away; break;
        case EffectKind::reveal_in:
        case EffectKind::reveal_out: pose[Property::reveal][0] *= 1.0f - away; break;
        case EffectKind::pulse: resize(1.0f + effect.amount * std::sin(pi * t)); break;
        case EffectKind::shake: move(effect.amount * (1.0f - t) * std::sin(2.0f * pi * 5.0f * t)); break;
        case EffectKind::jump: position[1] -= effect.amount * 4.0f * t * (1.0f - t); break;
        case EffectKind::fire: pose.fire = t; break;
        case EffectKind::count: break;
    }
}

// Where the position keys are heading at this frame, in degrees.
float travel_direction(const Track& position, double frame) {
    float degrees = 0.0f;
    const auto try_step = [&](double from, double to) {
        const Value a = position.at(from);
        const Value b = position.at(to);
        if (std::hypot(b[0] - a[0], b[1] - a[1]) < 0.001f) return false;
        degrees = std::atan2(b[1] - a[1], b[0] - a[0]) * 180.0f / pi;
        return true;
    };
    if (try_step(frame, frame + 0.1)) return degrees;
    // Standing still: keep looking the way it arrived, or already look the way it will leave.
    for (const Key& key : position.keys | std::views::reverse) {
        if (key.frame <= frame && try_step(key.frame - 1.0, key.frame)) return degrees;
    }
    for (const Key& key : position.keys) {
        if (key.frame >= frame && try_step(key.frame, key.frame + 1.0)) return degrees;
    }
    return degrees;
}

}  // namespace

Effect make_effect(EffectKind kind, std::int32_t start) {
    return Effect{
        .kind = kind,
        .start = start,
        .end = start + 15,
        .ease = {.kind = info(kind).ease},
        .amount = info(kind).amount,
        .direction = kind == EffectKind::shake ? 0.0f : 180.0f,
    };
}

Object::Object() {
    track(Property::scale).base = {1.0f, 1.0f};
    track(Property::opacity).base = {1.0f};
    track(Property::color).base = {1.0f, 1.0f, 1.0f};
    track(Property::reveal).base = {1.0f};
}

Object& Scene::add(Shape shape, std::string name) {
    Object& object = objects.emplace_back();
    object.id = next_id++;
    object.shape = shape;
    object.name = std::move(name);
    if (shape == Shape::text) object.height = 100.0f;
    if (shape == Shape::camera) {
        object.on_map = true;
        object.view.base = Camera{.zoom = width / 360.0}.value();
    }
    return object;
}

Object& Scene::duplicate(int id) {
    Object copy = *find(id);
    copy.id = next_id++;
    copy.name += " copy";
    return objects.emplace_back(std::move(copy));
}

void Scene::remove(int id) {
    std::erase_if(groups, [id](const Group& group) { return group.id == id; });
    for (Group& group : groups) {
        if (group.target == id) group.target = 0;
        if (group.follows == id) group.follows = 0;
        if (group.from_base == id) group.from_base = 0;
        if (group.to_base == id) group.to_base = 0;
    }
    std::erase_if(objects, [id](const Object& object) { return object.id == id; });
    cuts.remove_if([id](const CameraCut& cut) { return cut.camera == id; });
    if (look_through.camera == id) look_through.camera = 0;
    for (Object& object : objects) {
        if (object.parent == id) object.parent = 0;
        if (object.follows == id) object.follows = 0;
        if (object.path.from_base == id) object.path.from_base = 0;
        if (object.path.to_base == id) object.path.to_base = 0;
    }
}

Campaign* Scene::find_campaign(int id) {
    const auto found = std::ranges::find(campaigns, id, &Campaign::id);
    return found == campaigns.end() ? nullptr : &*found;
}

const Campaign* Scene::find_campaign(int id) const {
    const auto found = std::ranges::find(campaigns, id, &Campaign::id);
    return found == campaigns.end() ? nullptr : &*found;
}

void Scene::remove_campaign(int id, bool with_things) {
    const Campaign* campaign = find_campaign(id);
    if (!campaign) return;
    const std::vector<int> things = campaign->things;
    campaigns.remove_if([id](const Campaign& one) { return one.id == id; });
    if (!with_things) return;
    const auto is_part = [&](const auto& thing) { return std::ranges::contains(things, thing.id); };
    map.captures.remove_if(is_part);
    map.attacks.remove_if(is_part);
    map.relations.remove_if(is_part);
    sounds.remove_if(is_part);
    for (const int thing : things) if (find(thing) || find_group(thing)) remove(thing);
}

Object* Scene::find(int id) {
    const auto found = std::ranges::find(objects, id, &Object::id);
    return found == objects.end() ? nullptr : &*found;
}

const Object* Scene::find(int id) const {
    const auto found = std::ranges::find(objects, id, &Object::id);
    return found == objects.end() ? nullptr : &*found;
}

Group& Scene::add_group(std::string unit) {
    Group& group = groups.emplace_back();
    group.id = next_id++;
    group.name = unit + " group";
    group.unit = std::move(unit);
    return group;
}

Group* Scene::find_group(int id) {
    const auto found = std::ranges::find(groups, id, &Group::id);
    return found == groups.end() ? nullptr : &*found;
}

const Group* Scene::find_group(int id) const {
    const auto found = std::ranges::find(groups, id, &Group::id);
    return found == groups.end() ? nullptr : &*found;
}

// ---------------------------------------------------------------- what moves with what

namespace {

// Moves, turns and stretches a place: from the coordinates of one object to those around it.
struct Transform {
    float xx = 1, xy = 0, yx = 0, yy = 1, x = 0, y = 0;

    Value operator()(const Value& p) const { return {xx * p[0] + xy * p[1] + x, yx * p[0] + yy * p[1] + y}; }
    Transform operator*(const Transform& b) const {
        const Value move = (*this)({b.x, b.y});
        return {xx * b.xx + xy * b.yx, xx * b.xy + xy * b.yy, yx * b.xx + yy * b.yx, yx * b.xy + yy * b.yy, move[0], move[1]};
    }
    std::optional<Transform> back() const {
        const float size = xx * yy - xy * yx;
        if (std::abs(size) < 1e-9f) return std::nullopt;  // squashed flat
        Transform out{yy / size, -xy / size, -yx / size, xx / size, 0, 0};
        const Value move = out({x, y});
        out.x = -move[0];
        out.y = -move[1];
        return out;
    }
};

Transform transform_of(const Pose& pose) {
    const float angle = pose[Property::rotation][0] * pi / 180.0f;
    const float c = std::cos(angle), s = std::sin(angle);
    const Value &scale = pose[Property::scale], &position = pose[Property::position];
    return {c * scale[0], -s * scale[1], s * scale[0], c * scale[1], position[0], position[1]};
}

// From the object's own coordinates to those of its layer.
Transform to_layer(const Scene& scene, const Object& object, double frame) {
    Pose pose = pose_at(object, frame, scene.frames_per_second);
    const auto place = scene.path_place(object, frame);
    if (place) {
        pose[Property::position][0] += place->x;
        pose[Property::position][1] += place->y;
        if (object.face_travel) pose[Property::rotation][0] += place->heading;
    }
    const Object* around = place ? scene.find(scene.path_of(object.follows)->parent) : scene.find(object.parent);
    return around ? to_layer(scene, *around, frame) * transform_of(pose) : transform_of(pose);
}

template <class Change>
void change_places(Object& object, Change&& change) {
    Track& position = object.track(Property::position);
    position.base = change(position.base);
    for (Key& key : position.keys) key.value = change(key.value);
}

// Everything that is measured in the units of the layer, apart from the position. `size` only counts for the shape.
void scale_lengths(Object& object, float scale, float size) {
    for (float* side : {&object.width, &object.height, &object.corner, &object.outline}) *side *= scale * size;
    object.follow_side *= scale;
    for (Value& point : object.path.points) {
        for (float& number : point) number *= scale;
    }
    for (Motion& motion : object.motions) {
        if (motion.property != Property::position) continue;
        for (float& amount : motion.amount) amount *= scale;
    }
    for (Effect& effect : object.effects) {
        const bool is_distance = effect.kind == EffectKind::slide_in || effect.kind == EffectKind::slide_out ||
                                 effect.kind == EffectKind::shake || effect.kind == EffectKind::jump;
        if (is_distance) effect.amount *= scale;
    }
}

void scale_places(Object& object, float scale) {
    change_places(object, [scale](Value place) { return Value{place[0] * scale, place[1] * scale}; });
}

}  // namespace

Scene::MapPlace Scene::map_place(const Object& object, double frame) const {
    const Transform now = to_layer(*this, object, frame);
    return {now.x, now.y, std::atan2(now.yx, now.xx) * 180.0f / pi, std::hypot(now.xx, now.yx)};
}

Value Scene::from_object(const Object& object, Value point, double frame) const { return to_layer(*this, object, frame)(point); }

std::optional<Value> Scene::to_object(const Object& object, Value point, double frame) const {
    const auto back = to_layer(*this, object, frame).back();
    if (!back) return std::nullopt;
    return (*back)(point);
}

void scale_object(Object& object, float scale) {
    scale_places(object, scale);
    scale_lengths(object, scale, 1.0f);
}

const Object* Scene::path_of(int id) const {
    const Object* path = find(id);
    return path && path->shape == Shape::path ? path : nullptr;
}

const Object* Scene::leader(const Object& object) const {
    if (const Object* path = path_of(object.follows)) return path;
    return find(object.parent);
}

bool Scene::on_board(const Object& object) const {
    const Object* root = &object;
    while (const Object* next = leader(*root)) root = next;
    return root->on_map;
}

bool Scene::can_parent(int child, int parent) const {
    const Object *one = find(child), *other = find(parent);
    if (other && other->shape == Shape::camera) return false;
    if (one && other && one->shape == Shape::camera && !on_board(*other)) return false;
    for (const Object* object = find(parent); object; object = leader(*object)) {
        if (object->id == child) return false;
    }
    return true;
}

bool Scene::can_follow(int follower, int path) const {
    const Object* object = find(follower);
    if (!object || object->shape == Shape::path || !path_of(path) || !can_parent(follower, path)) return false;
    return object->shape != Shape::camera || on_board(*find(path));  // a camera looks at the map
}

std::optional<Scene::PathPlace> Scene::path_place(const Object& object, double frame) const {
    const Object* path = path_of(object.follows);
    if (!path) return std::nullopt;
    const double then = frame - object.follow_delay;
    const double part = path->path.progress(then);
    const auto curve = curve_of(path->path);
    const Value point = curve->at(part);
    const float heading = curve->heading(part), angle = heading * pi / 180.0f;
    const Pose pose = pose_at(*path, frame, frames_per_second);
    const Transform transform = transform_of(pose);
    const Value place = transform({point[0] - std::sin(angle) * object.follow_side, point[1] + std::cos(angle) * object.follow_side});
    return PathPlace{place[0], place[1], heading + pose[Property::rotation][0] + (path->path.goes_back(then) ? 180.0f : 0.0f)};
}

float Scene::out_of_base(const Object& object, double frame) const {
    const Object* path = path_of(object.follows);
    if (!path || (path->path.from_base == 0 && path->path.to_base == 0)) return 1;
    const double then = frame - object.follow_delay;
    const double length = curve_of(path->path)->length(), done = path->path.progress(then) * length;
    const double gate = std::max(1e-3, std::min(0.9 * object.width, 0.45 * length));
    double out = 1;
    if (path->path.from_base != 0) out = std::min(out, then <= path->path.depart ? 0.0 : done / gate);
    if (path->path.to_base != 0) out = std::min(out, (length - done) / gate);
    return static_cast<float>(std::clamp(out, 0.0, 1.0));
}

void Scene::detach(Object& object, double frame) const {
    if (!leader(object)) {
        object.parent = object.follows = 0;
        return;
    }
    if (object.shape == Shape::camera) {
        const Camera now = view_of(object, frame);
        const auto stay = [&](Value& view) {
            view[0] = static_cast<float>(now.x);
            view[1] = static_cast<float>(now.y);
        };
        stay(object.view.base);
        for (Key& key : object.view.keys) stay(key.value);
        object.track(Property::position) = {};
        object.parent = object.follows = 0;
        return;
    }
    // Its position is measured from something else now, and it must not jump.
    const Value offset = pose_at(object, frame, frames_per_second)[Property::position];
    const Transform before = to_layer(*this, object, frame);
    object.on_map = on_board(object);
    if (const Object* parent = find(object.parent); parent && !path_of(object.follows)) {
        const Transform around = to_layer(*this, *parent, frame);
        change_places(object, around);
    } else {
        change_places(object, [&](Value place) { return Value{place[0] + before.x - offset[0], place[1] + before.y - offset[1]}; });
    }
    object.parent = object.follows = 0;
}

void Scene::attach(Object& object, int parent, double frame) {
    detach(object, frame);
    const Object* around = find(parent);
    if (!around || !can_parent(object.id, parent)) return;
    if (object.shape == Shape::camera) {  // looks right at it
        object.parent = parent;
        return;
    }
    set_layer(object, on_board(*around), frame);
    if (const auto inside = to_layer(*this, *around, frame).back()) change_places(object, *inside);
    object.parent = parent;
}

void Scene::follow(Object& object, int path, double frame) {
    detach(object, frame);
    if (!can_follow(object.id, path)) return;
    set_layer(object, on_board(*path_of(path)), frame);
    Track& position = object.track(Property::position);
    position.base = {};  // right on the path. The way it had before does not matter anymore
    position.keys.clear();
    object.follows = path;
}

void Scene::set_on_map(Object& object, bool on_map, double frame) const {
    if (object.on_map == on_map || object.shape == Shape::camera) return;
    object.on_map = on_map;

    // The picture is p = (m / map_units - camera) * zoom + middle for the board, and p = (u + anchor) * ui_scale for the UI.
    const Camera camera = camera_at(frame);
    const double ui = ui_scale(), anchor_x = object.anchor[0] * ui_width(), anchor_y = object.anchor[1] * ui_height();
    const double middle_x = width / 2.0, middle_y = height / 2.0;
    const auto scale = static_cast<float>(on_map ? map_units / camera.zoom * ui : camera.zoom / map_units / ui);
    const bool is_root = !leader(object);
    if (is_root) {
        change_places(object, [&](Value position) {
            if (on_map) {
                return Value{static_cast<float>((((position[0] + anchor_x) * ui - middle_x) / camera.zoom + camera.x) * map_units),
                             static_cast<float>((((position[1] + anchor_y) * ui - middle_y) / camera.zoom + camera.y) * map_units)};
            }
            return Value{static_cast<float>(((position[0] / map_units - camera.x) * camera.zoom + middle_x) / ui - anchor_x),
                         static_cast<float>(((position[1] / map_units - camera.y) * camera.zoom + middle_y) / ui - anchor_y)};
        });
    } else {  // its place is only a distance to the one it moves with
        scale_places(object, scale);
    }
    // It is drawn as big as before. Only things on the board have a "steady" size.
    const float steady = on_map || object.parent != 0 ? 1.0f : steady_size(camera.zoom, object.made_at_zoom);
    const float things = object.parent != 0 || object.shape == Shape::path ? 1.0f : on_map ? 1.0f / map.things : map.things;
    if (!on_map) object.made_at_zoom = 0;
    scale_lengths(object, scale, steady * things);
}

void Scene::set_layer(Object& object, bool board, double frame) {
    const Object* root = &object;
    while (const Object* next = leader(*root)) root = next;
    for (Object& camera : objects) {  // a camera cannot leave the board, so it lets go
        if (board || camera.shape != Shape::camera) continue;
        for (const Object* above = leader(camera); above; above = leader(*above)) {
            if (above != root) continue;
            detach(camera, frame);
            break;
        }
    }
    for (Object& other : objects) {
        const Object* above = &other;
        while (const Object* next = leader(*above)) above = next;
        if (above == root) set_on_map(other, board, frame);
    }
}

void Scene::set_anchor(Object& object, float x, float y) const {
    const float right = (object.anchor[0] - x) * ui_width(), down = (object.anchor[1] - y) * ui_height();
    object.anchor = {x, y};
    if (!object.on_map && !leader(object)) change_places(object, [&](Value place) { return Value{place[0] + right, place[1] + down}; });
}

void Scene::resize(int new_width, int new_height) {
    const float before = ui_scale();
    width = new_width;
    height = new_height;
    const float bigger = ui_scale() / before;
    const auto zoom_in = [&](Value& value) {
        Camera camera = Camera::from(value);
        camera.zoom *= bigger;
        value = camera.value();
    };
    for (Object& object : objects) {
        object.made_at_zoom *= bigger;
        if (object.shape != Shape::camera) continue;
        zoom_in(object.view.base);
        for (Key& key : object.view.keys) zoom_in(key.value);
    }
    for (Group& group : groups) group.made_at_zoom *= bigger;
}

Camera Camera::from(const Value& value) { return {value[0], value[1], std::exp(static_cast<double>(value[2]))}; }

Value Camera::value() const {
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(std::log(zoom)), 0.0f};
}

// Flying from one view to another: the middle must move by how much of the zooming is done. At a steady speed,
// the target would leave the picture halfway and come back.
static Camera fly(const Camera& a, const Camera& b, double part) {
    Camera now{std::lerp(a.x, b.x, part), std::lerp(a.y, b.y, part), std::exp(std::lerp(std::log(a.zoom), std::log(b.zoom), part))};
    if (std::abs(std::log(b.zoom / a.zoom)) < 0.15) return now;
    const double moved = (1.0 / a.zoom - 1.0 / now.zoom) / (1.0 / a.zoom - 1.0 / b.zoom);
    now.x = std::lerp(a.x, b.x, moved);
    now.y = std::lerp(a.y, b.y, moved);
    return now;
}

static Camera view_at(const Track& view, double frame) {
    const Camera now = Camera::from(view.at(frame));
    if (view.after_last != AfterLast::stay) return now;
    const auto next = std::ranges::find_if(view.keys, [frame](const Key& key) { return key.frame > frame; });
    if (next == view.keys.begin() || next == view.keys.end() || std::prev(next)->arc != 0.0f) return now;
    const Camera a = Camera::from(std::prev(next)->value), b = Camera::from(next->value);
    const double way = std::log(b.zoom / a.zoom);
    return std::abs(way) < 0.15 ? now : fly(a, b, std::log(now.zoom / a.zoom) / way);
}

Camera Scene::view_of(const Object& camera, double frame) const {
    Camera view = view_at(camera.view, frame);
    // With a path, or something it moves with, that decides where it is. The position is the distance to it, and
    // it also has the shaking and all other effects.
    if (const auto place = path_place(camera, frame)) {
        view.x = place->x / map_units;
        view.y = place->y / map_units;
    } else if (const Object* parent = find(camera.parent)) {
        const Transform around = to_layer(*this, *parent, frame);
        view.x = around.x / map_units;
        view.y = around.y / map_units;
    }
    const Value offset = pose_at(camera, frame, frames_per_second)[Property::position];
    view.x += offset[0] / map_units;
    view.y += offset[1] / map_units;
    return view;
}

const Object* Scene::live_camera(double frame, bool film) const {
    const auto camera = [this](int id) {
        const Object* object = find(id);
        return object && object->shape == Shape::camera ? object : nullptr;
    };
    if (const Object* chosen = camera(film ? 0 : look_through.camera)) return chosen;
    const CameraCut* latest = nullptr;
    for (const CameraCut& cut : cuts) {
        if (cut.frame <= frame && camera(cut.camera) && (!latest || cut.frame >= latest->frame)) latest = &cut;
    }
    if (latest) return camera(latest->camera);
    const auto first = std::ranges::find(objects, Shape::camera, &Object::shape);
    return first == objects.end() ? nullptr : &*first;
}

Camera Scene::camera_at(double frame) const {
    if (look_through.free) return *look_through.free;
    const Object* camera = live_camera(frame);
    if (!camera) return Camera{.zoom = width / 360.0};
    const Camera view = view_of(*camera, frame);
    if (look_through.camera == camera->id) return view;
    // Still on its way from the last one?
    const CameraCut* latest = nullptr;
    for (const CameraCut& cut : cuts) {
        if (cut.frame <= frame && find(cut.camera) && (!latest || cut.frame >= latest->frame)) latest = &cut;
    }
    if (!latest || latest->fly <= 0 || frame >= latest->frame + latest->fly) return view;
    const Object* before = live_camera(latest->frame - 0.5);
    if (!before || before == camera) return view;
    return fly(view_of(*before, frame), view, latest->ease(static_cast<float>((frame - latest->frame) / latest->fly)));
}

const std::string& MapLayer::owner_at(const std::string& region, const std::string& original, double frame) const {
    const Capture* latest = nullptr;
    for (const Capture& capture : captures) {
        if (capture.pushed_back || capture.region != region || frame < capture.frame + capture.length) continue;
        if (!latest || capture.frame >= latest->frame) latest = &capture;
    }
    if (latest) return latest->owner;
    const auto start = start_owners.find(region);
    return start == start_owners.end() ? original : start->second;
}

Relation MapLayer::relation_at(const std::string& a, const std::string& b, Relation original, double frame) const {
    const RelationChange* latest = nullptr;
    for (const RelationChange& change : relations) {
        const bool is_them = (change.a == a && change.b == b) || (change.a == b && change.b == a);
        if (is_them && change.frame <= frame && (!latest || change.frame >= latest->frame)) latest = &change;
    }
    return latest ? latest->relation : original;
}

void MapLayer::set_relation(const std::string& a, const std::string& b, Relation original, Relation wanted, std::int32_t frame) {
    if (a == b) return;
    relations.remove_if([&](const RelationChange& change) {
        return change.frame == frame && ((change.a == a && change.b == b) || (change.a == b && change.b == a));
    });
    if (relation_at(a, b, original, frame) != wanted) {
        relations.push_back({.frame = frame, .a = a, .b = b, .relation = wanted, .announce = frame > 0});
    }
    // A change that no longer changes anything goes away: peace after a war that was taken back.
    for (auto change = relations.begin(); change != relations.end();) {
        const bool is_them = (change->a == a && change->b == b) || (change->a == b && change->b == a);
        const bool needed = !is_them || relation_at(a, b, original, change->frame - 0.5) != change->relation;
        change = needed ? std::next(change) : relations.erase(change);
    }
}

float darkness_at(const Night& night, double seconds, double longitude) {
    const double hour = night.hour + night.speed * seconds + longitude / 15.0;
    const double from_midnight = std::abs(std::remainder(hour, 24.0));  // 0 to 12
    const double part = std::clamp((7.5 - from_midnight) / 2.5, 0.0, 1.0);
    return static_cast<float>(part * part * (3 - 2 * part));
}

float steady_size(double zoom, double made_at_zoom) {
    if (made_at_zoom <= 0.0 || zoom <= 0.0) return 1.0f;
    const double closer = zoom / made_at_zoom;
    return static_cast<float>(std::clamp(std::pow(closer, 0.4), 0.3, 3.5) / closer);
}

Pose pose_at(const Object& object, double frame, double frames_per_second) {
    Pose pose;
    for (std::size_t i = 0; i < property_count; ++i) pose.values[i] = object.tracks[i].at(frame);
    if (object.face_travel) pose[Property::rotation][0] += travel_direction(object.track(Property::position), frame);
    for (const Motion& motion : object.motions) apply(motion, frame / frames_per_second, pose);
    for (const Effect& effect : object.effects) {
        if (is_active(effect, object.effects, frame)) apply(effect, frame, pose);
    }
    for (std::size_t i = 0; i < property_count; ++i) {
        if (!property_infos[i].zero_to_one) continue;
        for (float& value : pose.values[i]) value = std::clamp(value, 0.0f, 1.0f);
    }
    return pose;
}

}  // namespace animation
