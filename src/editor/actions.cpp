// What can be done with everything that is selected: several objects and groups, or several places on the map.
#include <algorithm>
#include <cmath>
#include <ranges>
#include <string>

#include "editor/editor.hpp"
#include "group_render.hpp"
#include "map.hpp"

using animation::Camera;
using animation::Group;
using animation::Object;
using animation::Property;
using animation::Relation;
using animation::Shape;
using animation::Value;

// ---------------------------------------------------------------- objects and groups

std::set<int> Editor::selection() const {
    std::set<int> ids = others;
    ids.insert(selected_object);
    std::erase_if(ids, [this](int id) { return !scene.find(id) && !scene.find_group(id); });  // undo can take them away
    return ids;
}

void Editor::select_all(const std::vector<int>& ids) {
    select(ids.empty() ? 0 : ids.back());
    others.insert(ids.begin(), ids.end());
    others.erase(selected_object);
}

void Editor::toggle(int id) {
    std::set<int> ids = selection();
    const bool was_there = ids.erase(id) > 0;
    const int main = !was_there ? id : ids.contains(selected_object) ? selected_object : ids.empty() ? 0 : *ids.rbegin();
    select(main);
    others = std::move(ids);
    others.erase(main);
}

// Calls it for every selected object and group. They have the same names for what they share.
template <class Change>
static void for_each_selected(Editor& editor, Change&& change) {
    const std::set<int> ids = editor.selection();
    for (Object& object : editor.scene.objects) if (ids.contains(object.id)) change(object);
    for (Group& group : editor.scene.groups) if (ids.contains(group.id)) change(group);
}

void duplicate_selected(Editor& editor) {
    editor.select_all(animation::paste_things(editor.scene, animation::copy_things(editor.scene, editor.selection()), " copy"));
}

void remove_selected(Editor& editor) {
    const std::set<int> ids = editor.selection();
    if (editor.campaign()) editor.scene.remove_campaign(editor.selected_object);
    for (const int id : ids) editor.scene.remove(id);
    editor.select(0);
}

void copy_selected(Editor& editor) {
    const std::set<int> ids = editor.selection();
    if (ids.empty()) return;
    editor.clipboard = animation::copy_things(editor.scene, ids);
    editor.timeline.copied.clear();  // the last thing that was copied is the one to paste
    editor.message = ids.size() == 1 ? "Copied" : "Copied " + std::to_string(ids.size()) + " things";
}

void hide_selected(Editor& editor) {
    bool any_shown = false;
    for_each_selected(editor, [&](const auto& thing) { any_shown |= !thing.hidden; });
    for_each_selected(editor, [&](auto& thing) { thing.hidden = any_shown; });
    editor.message = any_shown ? "Hidden, also in the film. Press the key again to show it" : "Shown again";
}

void lock_selected(Editor& editor) {
    bool any_free = false;
    for_each_selected(editor, [&](const auto& thing) { any_free |= !thing.locked; });
    for_each_selected(editor, [&](auto& thing) { thing.locked = any_free; });
    editor.message = any_free ? "Locked: the mouse goes through it in the preview. Select it in the list to unlock it" : "Unlocked";
}

void set_times(Editor& editor, bool start) {
    editor.go_to(editor.frame);
    const std::int32_t now = editor.whole_frame();
    for_each_selected(editor, [&](auto& thing) {
        if (start) {
            thing.start = now;
            if (thing.end >= 0) thing.end = std::max(thing.end, now + 1);
        } else {
            thing.end = std::max(1, now);
            thing.start = std::min(thing.start, thing.end - 1);
        }
    });
}

void select_everything(Editor& editor) {
    std::vector<int> ids;
    const auto add = [&](const auto& thing) { if (!thing.locked && thing.exists_at(editor.frame)) ids.push_back(thing.id); };
    for (const Object& object : editor.scene.objects) if (object.shape != Shape::camera) add(object);
    for (const Group& group : editor.scene.groups) add(group);
    editor.select_all(ids);
}

void select_next(Editor& editor, int step) {
    std::vector<int> ids;
    for (const Object& object : editor.scene.objects) ids.push_back(object.id);
    for (const Group& group : editor.scene.groups) ids.push_back(group.id);
    if (ids.empty()) return;
    const auto now = std::ranges::find(ids, editor.selected_object);
    const int count = static_cast<int>(ids.size());
    const int at = now == ids.end() ? (step > 0 ? 0 : count - 1) : (static_cast<int>(now - ids.begin()) + step + count) % count;
    editor.select(ids[static_cast<std::size_t>(at)]);
    show_tab("Inspector");
}

void move_in_list(Editor& editor, int step) {
    auto& objects = editor.scene.objects;
    const auto selected = std::ranges::find(objects, editor.selected_object, &Object::id);
    if (selected == objects.end()) return;
    // Only things in the same layer are above or below each other.
    const bool board = editor.scene.on_board(*selected);
    for (auto other = selected; step > 0 ? std::next(other) != objects.end() : other != objects.begin();) {
        other += step;
        if (editor.scene.on_board(*other) != board) continue;
        std::iter_swap(selected, other);
        return;
    }
}

void move_things(Editor& editor, const std::set<int>& ids, SkVector moved, bool whole) {
    const std::optional<SkMatrix> to_groups = group_matrix(editor.scene, editor.frame).invert();
    for (const int id : animation::leaders_of(editor.scene, ids)) {
        if (Object* object = editor.scene.find(id)) {
            if (object->shape == Shape::camera) continue;
            // The position is measured in the coordinates of the parent or the map.
            const std::optional<SkMatrix> to_parent = parent_matrix(editor.scene, *object, editor.frame).invert();
            if (!to_parent) continue;
            keep_on_ground(editor, id, whole);
            const SkVector there = to_parent->mapVector(moved.x(), moved.y());
            animation::Track& position = object->track(Property::position);
            const auto change = [&](Value& place) {
                place[0] += there.x();
                place[1] += there.y();
            };
            if (whole) {
                change(position.base);
                for (animation::Key& key : position.keys) change(key.value);
            } else {  // if it has keys, that sets one on this frame
                Value place = position.at(editor.whole_frame());
                change(place);
                position.set(editor.whole_frame(), place);
            }
        } else if (Group* group = editor.scene.find_group(id); group && to_groups) {
            const SkVector there = to_groups->mapVector(moved.x(), moved.y());
            keep_on_ground(editor, id);
            move_handle(*group, {HandleKind::from, 0}, there);
            move_handle(*group, {HandleKind::to, 0}, there);
            for (std::size_t i = 0; i < group->via.size(); ++i) move_handle(*group, {HandleKind::via, static_cast<int>(i)}, there);
        }
    }
}

SkRect box_of(const Editor& editor, int id) {
    if (const Group* group = editor.scene.find_group(id)) return group_box(editor.assets, editor.scene, *group, editor.frame);
    const Object* object = editor.scene.find(id);
    if (!object || object->shape == Shape::camera) return SkRect::MakeEmpty();
    const std::array<SkPoint, 4> corners = object_corners(editor.assets.typeface, editor.scene, *object, editor.frame);
    SkRect box;
    box.setBounds(corners);
    return box;
}

void paste_copied(Editor& editor, std::optional<SkPoint> place) {
    if (editor.clipboard.empty()) return;
    const std::vector<int> pasted = animation::paste_things(editor.scene, editor.clipboard);
    editor.go_to(editor.frame);
    if (place) {
        SkRect all = SkRect::MakeEmpty();
        for (const int id : pasted) all.join(box_of(editor, id));
        if (!all.isEmpty()) move_things(editor, {pasted.begin(), pasted.end()}, *place - all.center(), true);
    }
    editor.select_all(pasted);
}

// ---------------------------------------------------------------- where the preview looks

SkPoint map_place(const Editor& editor, SkPoint point) {
    const std::optional<SkMatrix> inverse = map_matrix(editor.scene, editor.frame).invert();
    return inverse ? inverse->mapPoint(point) : SkPoint{};
}

// So that `box`, which is on the map, takes up `part` of the picture.
static void look_at(Editor& editor, const SkRect& box, double part) {
    const double x = editor.scene.width * part / std::max(box.width(), 1e-4f), y = editor.scene.height * part / std::max(box.height(), 1e-4f);
    editor.go_to(editor.frame);
    editor.looks_through_selected = false;
    editor.free_view = Camera{.x = box.centerX(), .y = box.centerY(), .zoom = std::clamp(std::min(x, y), 1.0, 5000.0)};
}

void focus_selected(Editor& editor) {
    if (!editor.assets.world || !editor.scene.map.shown) return;
    editor.go_to(editor.frame);
    if (const std::set<int> ids = editor.selection(); !ids.empty()) {
        if (const Object* camera = editor.object(); camera && camera->shape == Shape::camera) {
            editor.free_view = editor.scene.view_of(*camera, editor.frame);
            return;
        }
        // Where they are does not depend on the camera, but how that is worked out does.
        SkRect all = SkRect::MakeEmpty();
        const std::optional<SkMatrix> inverse = map_matrix(editor.scene, editor.frame).invert();
        for (const int id : ids) {
            const Object* object = editor.scene.find(id);
            if (!inverse || (object && !editor.scene.on_board(*object))) continue;
            all.join(inverse->mapRect(box_of(editor, id)));
        }
        if (all.isEmpty()) editor.message = "It is not on the map at this frame";
        else look_at(editor, all, 0.3);
        return;
    }
    SkRect all = SkRect::MakeEmpty();
    const warera::World& world = *editor.assets.world;
    for (const int region : picked_regions(editor)) all.join(world.regions[static_cast<std::size_t>(region)].bounds);
    if (!all.isEmpty()) look_at(editor, all, 0.7);
}

void look_at_world(Editor& editor) {
    editor.go_to(editor.frame);
    editor.looks_through_selected = false;
    editor.free_view = Camera{.x = 0, .y = 0, .zoom = editor.scene.width / 360.0};
}

// ---------------------------------------------------------------- land

std::string owner_now(const Editor& editor, int region) {
    const warera::Region& one = editor.assets.world->regions[static_cast<std::size_t>(region)];
    return editor.scene.map.owner_at(one.id, one.owner, editor.frame);
}

bool is_picked(const Editor& editor, const MapPick& pick, int region) {
    if (!pick.region.empty()) return editor.assets.world->regions[static_cast<std::size_t>(region)].id == pick.region;
    return !pick.country.empty() && owner_now(editor, region) == pick.country;
}

std::vector<int> picked_regions(const Editor& editor) {
    std::vector<int> regions;
    if (!editor.assets.world) return regions;
    const std::vector<MapPick> picks = editor.map_choice.all();
    for (int i = 0; i < static_cast<int>(editor.assets.world->regions.size()); ++i) {
        if (std::ranges::any_of(picks, [&](const MapPick& pick) { return is_picked(editor, pick, i); })) regions.push_back(i);
    }
    return regions;
}

std::vector<std::string> picked_countries(const Editor& editor) {
    std::vector<std::string> countries;
    for (const MapPick& pick : editor.map_choice.all()) {
        const int region = editor.assets.world->region_index(pick.region);
        const std::string country = region < 0 ? pick.country : owner_now(editor, region);
        if (!country.empty() && !std::ranges::contains(countries, country)) countries.push_back(country);
    }
    return countries;
}

void relate_now(Editor& editor, const std::string& a, const std::string& b, Relation relation) {
    if (a == b || a.empty() || b.empty()) return;
    editor.go_to(editor.frame);
    const Relation original = original_relation(*editor.assets.world, a, b);
    if (editor.scene.map.relation_at(a, b, original, editor.frame) == relation) return;
    editor.scene.map.set_relation(a, b, original, relation, editor.whole_frame());
    editor.forget_selection();
}

// The film gets longer if this happens after its end.
static void make_room(Editor& editor, std::int32_t end) {
    if (end <= editor.scene.length) return;
    editor.scene.length = end;
    editor.message += ". The film is longer now";
}

void capture_now(Editor& editor, const std::vector<int>& regions, const std::string& owner) {
    editor.go_to(editor.frame);
    const bool as_capture = std::exchange(editor.world_window.as_capture, true);
    for (const int region : regions) give_region(editor, editor.assets.world->regions[static_cast<std::size_t>(region)].id, owner);
    editor.world_window.as_capture = as_capture;
    editor.message = "Captured from this frame on";
    make_room(editor, editor.whole_frame() + editor.world_window.capture_length);
}

void attack_now(Editor& editor, const std::string& attacker, const std::vector<int>& regions) {
    editor.go_to(editor.frame);
    const std::int32_t start = editor.whole_frame(), taken = start + static_cast<std::int32_t>(std::lround(2 * editor.scene.frames_per_second));
    const std::int32_t length = std::max(1, editor.world_window.capture_length);
    int attacked = 0;
    animation::give_ids(editor.scene);
    const int first_id = editor.scene.next_id;
    animation::AttackSettings settings{.attackers = {attacker}, .defenders = {}, .regions = {}, .bases = {}, .length = taken + length - start, .tanks = false, .ships = false, .jets = false, .cards = false};  // if it is changed later
    for (const int index : regions) {
        const warera::Region& region = editor.assets.world->regions[static_cast<std::size_t>(index)];
        const std::string owner = owner_now(editor, index);
        if (owner == attacker) continue;
        // From the land that was selected together with it, or else from the nearest.
        std::string from = nearest_land(editor, attacker, index);
        for (const MapPick& pick : editor.map_choice.all()) {
            const int other = editor.assets.world->region_index(pick.region);
            if (other >= 0 && owner_now(editor, other) == attacker) from = pick.region;
        }
        relate_now(editor, attacker, owner, Relation::war);
        editor.scene.map.attacks.push_back({.start = start, .from = from, .region = region.id, .attacker = attacker});
        editor.scene.map.captures.push_back({.frame = taken, .length = length, .region = region.id, .owner = attacker});
        ++attacked;
        settings.regions.push_back(region.id);
        if (!std::ranges::contains(settings.defenders, owner)) settings.defenders.push_back(owner);
    }
    if (attacked == 0) return;
    const std::string who = country_film_name(*editor.assets.world, editor.scene.map, attacker);
    const std::string whom = attacked == 1 ? editor.assets.world->regions[static_cast<std::size_t>(editor.assets.world->region_index(settings.regions.front()))].name : std::to_string(attacked) + " regions";
    finish_campaign(editor, {.id = 0, .name = who + " against " + whom, .start = start, .settings = settings, .things = {}}, first_id);
    editor.message = who + " attacks, and wins two seconds later. Move it in the timeline";
    make_room(editor, taken + length);
}
