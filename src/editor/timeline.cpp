#include <imgui.h>
#include <imgui_internal.h>  // which item has the mouse wheel

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <ranges>
#include <string>

#include "animation/events.hpp"
#include "animation/timing.hpp"
#include "editor/commands.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"

using animation::Effect;
using animation::Key;
using animation::Object;
using animation::Track;

namespace {

// ---------------------------------------------------------------- change the look here

constexpr ImU32 back = IM_COL32(28, 31, 37, 255), row_back = IM_COL32(36, 40, 47, 255), object_back = IM_COL32(44, 49, 58, 255);
constexpr ImU32 grid = IM_COL32(255, 255, 255, 14), strong_grid = IM_COL32(255, 255, 255, 30), after_film = IM_COL32(0, 0, 0, 90);
constexpr ImU32 key_color = IM_COL32(222, 224, 230, 255), key_selected = IM_COL32(255, 196, 84, 255), key_outline = IM_COL32(18, 20, 24, 255);
constexpr ImU32 playhead = IM_COL32(236, 84, 84, 255), snap_line = IM_COL32(255, 196, 84, 200), chain_color = IM_COL32(150, 214, 255, 255);
constexpr ImU32 exists_color = IM_COL32(120, 150, 110, 255), travel_color = IM_COL32(82, 152, 214, 255), march_color = IM_COL32(106, 178, 106, 255),
                fight_color = IM_COL32(222, 110, 84, 255), effect_color = IM_COL32(150, 120, 214, 255), sound_color = IM_COL32(70, 170, 160, 255);

constexpr float row_height = 1.55f, usual_names = 11.0f;  // in letters
constexpr float key_reach = 0.62f, edge_reach = 0.4f;     // how close the mouse has to be, in letters
constexpr float snap_reach = 0.5f;

// ---------------------------------------------------------------- what is in the timeline

enum class MarkKind { key, start, end, summary };

// Something at a frame that can be dragged. A summary stands for all keys of an object on this frame.
struct Mark {
    MarkKind kind = MarkKind::key;
    std::vector<std::int32_t*> frames;
    bool until_the_end = false;  // the frame is below 0: it ends together with the film
    ImU32 color = 0;             // 0: the usual one
    std::string name{};          // written next to it
};

// From one frame to another. It can be dragged as a whole, with everything in `frames`.
struct Bar {
    std::int32_t from = 0, to = 0;
    ImU32 color = 0;
    std::vector<std::int32_t*> frames;
    bool selects = false;  // a click selects these frames. Otherwise it selects the object
};

struct Row {
    std::string name;
    int id = 0;             // the object or group that a click on the name selects
    bool is_child = false, can_open = false, is_open = false;
    bool shown = true;
    std::vector<Bar> bars{};
    std::vector<Mark> marks{};
    Track* track = nullptr;  // a double-click adds a key to it
};

using Rows = std::vector<Row>;

ImU32 color_of(const animation::Marker& marker) { return ImGui::ColorConvertFloat4ToU32({marker.color[0], marker.color[1], marker.color[2], 1}); }

Mark key_mark(std::int32_t& frame) { return {MarkKind::key, {&frame}}; }

void add_ends(Row& row, std::int32_t& from, std::int32_t& to, ImU32 color, std::int32_t length) {
    const bool open = to < 0;
    row.bars.push_back({from, open ? length : to, color, {&from}, true});
    if (!open) row.bars.back().frames.push_back(&to);
    row.marks.push_back({MarkKind::start, {&from}});
    row.marks.push_back({MarkKind::end, {&to}, open});
}

bool is_open(const Editor& editor, int id) {
    const Timeline& timeline = editor.timeline;
    return timeline.opened.contains(id) || ((editor.show_all_rows || id == editor.selected_object) && !timeline.closed.contains(id));
}

void add_object(Editor& editor, Rows& rows, Object& object) {
    Row row{.name = object.name, .id = object.id, .is_open = is_open(editor, object.id)};
    Rows children;
    const auto add_track = [&](const char* name, Track& track) {
        if (track.keys.empty()) return;
        Row child{.name = name, .id = object.id, .is_child = true, .track = &track};
        for (Key& key : track.keys) child.marks.push_back(key_mark(key.frame));
        children.push_back(std::move(child));
    };
    add_track("Movement", object.view);
    for (std::size_t i = 0; i < animation::property_count; ++i) add_track(animation::property_infos[i].name, object.tracks[i]);
    for (Effect& effect : object.effects) {
        Row child{.name = info(effect.kind).name, .id = object.id, .is_child = true};
        add_ends(child, effect.start, effect.end, effect_color, editor.scene.length);
        children.push_back(std::move(child));
    }
    if (object.shape == animation::Shape::battle) {
        Row child{.name = "Fights", .id = object.id, .is_child = true};
        add_ends(child, object.battle.start, object.battle.end, fight_color, editor.scene.length);
        children.push_back(std::move(child));
    }
    if (object.shape == animation::Shape::path) {
        Row child{.name = "Travel", .id = object.id, .is_child = true};
        add_ends(child, object.path.depart, object.path.arrive, travel_color, editor.scene.length);
        children.push_back(std::move(child));
    }

    // The bar shows when the object exists. Dragging it takes everything that the object does along.
    add_ends(row, object.start, object.end, exists_color, editor.scene.length);
    Bar& bar = row.bars.back();
    bar.selects = false;
    if (object.start == 0 && object.end < 0) bar.frames.clear();  // it is always there: nothing to move
    std::map<std::int32_t, Mark> together;
    for (const Row& child : children) {
        for (const Mark& mark : child.marks) {
            const animation::Thing part{object.id, mark.frames.front() == &object.battle.start || mark.frames.front() == &object.battle.end ? animation::Part::fight
                                                   : mark.frames.front() == &object.path.depart || mark.frames.front() == &object.path.arrive ? animation::Part::travel : animation::Part::whole};
            const bool own_link = part.part != animation::Part::whole && link_of(editor.scene, part);  // then it does not come along
            if (!bar.frames.empty() && !own_link) bar.frames.push_back(mark.frames.front());
            Mark& all = together[*mark.frames.front()];
            all.kind = MarkKind::summary;
            all.frames.push_back(mark.frames.front());
        }
    }
    for (Mark& mark : together | std::views::values) row.marks.push_back(std::move(mark));

    row.can_open = !children.empty();
    const bool open = row.is_open;
    rows.push_back(std::move(row));
    for (Row& child : children) {
        child.shown = open;
        rows.push_back(std::move(child));
    }
}

// The bar goes from leaving to arriving. The second one is the time in which the group shoots.
void add_group(Editor& editor, Rows& rows, animation::Group& group) {
    Row row{.name = group.name, .id = group.id, .can_open = group.target != 0, .is_open = is_open(editor, group.id)};
    if (const Object* path = editor.scene.path_of(group.follows)) {  // the times are those of the path
        row.bars.push_back({path->path.depart, path->path.arrive, travel_color, {}, false});
    } else {
        add_ends(row, group.depart, group.arrive, march_color, editor.scene.length);
        if (group.target != 0 && !link_of(editor.scene, {group.id, animation::Part::fight})) row.bars.back().frames.insert(row.bars.back().frames.end(), {&group.fight_start, &group.fight_end});
        row.bars.back().selects = false;
    }
    const bool open = row.is_open;
    rows.push_back(std::move(row));
    if (group.target == 0) return;
    Row child{.name = "Shoots", .id = group.id, .is_child = true, .shown = open};
    add_ends(child, group.fight_start, group.fight_end, fight_color, editor.scene.length);
    rows.push_back(std::move(child));
}

// When which camera is used, and what happens on the map.
void add_map(Editor& editor, Rows& rows) {
    animation::Scene& scene = editor.scene;
    animation::MapLayer& map = scene.map;
    if (map.world.empty()) return;
    if (scene.live_camera(0)) {
        // Every key switches to another camera, and every camera has its own color.
        Row row{.name = "Camera"};
        scene.cuts.sort([](const auto& a, const auto& b) { return a.frame < b.frame; });
        const auto add_bar = [&](std::int32_t from, std::int32_t to) {
            const Object* camera = scene.live_camera(from, true);
            if (camera && to > from) row.bars.push_back({from, to, camera_color(editor, camera->id), {}, false});
        };
        std::int32_t from = 0;
        for (animation::CameraCut& cut : scene.cuts) {
            add_bar(from, std::min(cut.frame, scene.length));
            from = cut.frame;
            row.marks.push_back(key_mark(cut.frame));
        }
        add_bar(from, scene.length);
        rows.push_back(std::move(row));
    }
    for (animation::Campaign& campaign : scene.campaigns) {  // dragging it takes everything in it along
        Row row{.name = campaign.name, .id = campaign.id};
        row.bars.push_back({campaign.start, animation::span_of(scene, {campaign.id})->end, fight_color, {&campaign.start}, true});
        row.marks.push_back(key_mark(campaign.start));
        rows.push_back(std::move(row));
    }
    if (!map.captures.empty()) {
        Row row{.name = "Captures"};
        for (animation::Capture& capture : map.captures) {
            row.bars.push_back({capture.frame, capture.frame + capture.length, fight_color, {&capture.frame}, true});
            row.marks.push_back(key_mark(capture.frame));
        }
        rows.push_back(std::move(row));
    }
    if (!map.relations.empty()) {
        Row row{.name = "War and peace"};
        for (animation::RelationChange& change : map.relations) row.marks.push_back(key_mark(change.frame));
        rows.push_back(std::move(row));
    }
    if (!map.attacks.empty()) {
        Row row{.name = "Attacks"};
        for (animation::Attack& attack : map.attacks) add_ends(row, attack.start, attack.end, fight_color, scene.length);
        rows.push_back(std::move(row));
    }
}

Rows all_rows(Editor& editor) {
    Rows rows;
    if (!editor.scene.markers.empty()) {
        Row row{.name = "Markers"};
        for (animation::Marker& marker : editor.scene.markers) {
            row.marks.push_back(key_mark(marker.frame));
            row.marks.back().color = color_of(marker);
            row.marks.back().name = marker.name;
        }
        rows.push_back(std::move(row));
    }
    add_map(editor, rows);
    for (animation::Sound& sound : editor.scene.sounds) {
        Row row{.name = std::filesystem::path(sound.file).stem().string()};
        add_ends(row, sound.start, sound.end, sound_color, editor.scene.length);
        rows.push_back(std::move(row));
    }
    for (Object& object : editor.scene.objects | std::views::reverse) add_object(editor, rows, object);  // front on top
    for (animation::Group& group : editor.scene.groups | std::views::reverse) add_group(editor, rows, group);
    return rows;
}

template <typename Change>
void for_each_track(Editor& editor, Change change) {
    for (Object& object : editor.scene.objects) {
        for (Track& track : object.tracks) change(track);
        change(object.view);
    }
}

// The other windows want to know what is selected, and not only which frames.
void tell_selection(Editor& editor) {
    const auto is_selected = [&](const std::int32_t& frame) { return editor.timeline.selected.contains(&frame); };
    editor.selected_keys.clear();
    editor.selected_effects.clear();
    editor.selected_captures.clear();
    editor.selected_relations.clear();
    editor.selected_attacks.clear();
    editor.selected_cuts.clear();
    editor.selected_sounds.clear();
    editor.selected_markers.clear();
    if (editor.timeline.selected.empty()) return;
    for_each_track(editor, [&](Track& track) { for (Key& key : track.keys) if (is_selected(key.frame)) editor.selected_keys.push_back(&key); });
    for (Object& object : editor.scene.objects) {
        for (Effect& effect : object.effects) if (is_selected(effect.start) || is_selected(effect.end)) editor.selected_effects.push_back(&effect);
    }
    animation::MapLayer& map = editor.scene.map;
    for (auto& capture : map.captures) if (is_selected(capture.frame)) editor.selected_captures.push_back(&capture);
    for (auto& change : map.relations) if (is_selected(change.frame)) editor.selected_relations.push_back(&change);
    for (auto& attack : map.attacks) if (is_selected(attack.start) || is_selected(attack.end)) editor.selected_attacks.push_back(&attack);
    for (auto& cut : editor.scene.cuts) if (is_selected(cut.frame)) editor.selected_cuts.push_back(&cut);
    for (auto& sound : editor.scene.sounds) if (is_selected(sound.start) || is_selected(sound.end)) editor.selected_sounds.push_back(&sound);
    for (auto& marker : editor.scene.markers) if (is_selected(marker.frame)) editor.selected_markers.push_back(&marker);
}

// ---------------------------------------------------------------- changes

void delete_selected(Editor& editor) {
    const auto is_selected = [](const auto& selection, const auto& item) {
        return std::ranges::find(selection, &item) != selection.end();
    };
    const auto delete_keys = [&](Track& track) {
        const animation::Value value = track.at(editor.frame);
        const auto removed = track.keys.remove_if([&](const Key& key) { return is_selected(editor.selected_keys, key); });
        if (removed > 0 && track.keys.empty()) track.base = value;  // stay as it looks right now
    };
    editor.scene.sounds.remove_if([&](const animation::Sound& sound) { return is_selected(editor.selected_sounds, sound); });
    editor.scene.markers.remove_if([&](const animation::Marker& marker) { return is_selected(editor.selected_markers, marker); });
    editor.scene.cuts.remove_if([&](const animation::CameraCut& cut) { return is_selected(editor.selected_cuts, cut); });
    editor.scene.map.captures.remove_if(
        [&](const animation::Capture& capture) { return is_selected(editor.selected_captures, capture); });
    editor.scene.map.relations.remove_if([&](const animation::RelationChange& change) { return is_selected(editor.selected_relations, change); });
    editor.scene.map.attacks.remove_if([&](const animation::Attack& attack) { return is_selected(editor.selected_attacks, attack); });
    for (Object& object : editor.scene.objects) {
        for (Track& track : object.tracks) delete_keys(track);
        delete_keys(object.view);
        object.effects.remove_if([&](const Effect& effect) { return is_selected(editor.selected_effects, effect); });
    }
    editor.forget_selection();
}

void select_keys(Editor& editor, const std::vector<Key*>& keys) {
    editor.timeline.selected.clear();
    for (const Key* key : keys) editor.timeline.selected.insert(&key->frame);
}

// Keys that were dropped onto others replace them.
void finish_move(Editor& editor) {
    const std::set<const std::int32_t*> dragged(editor.timeline.dragged.begin(), editor.timeline.dragged.end());
    for_each_track(editor, [&](Track& track) {
        std::vector<Key*> in_track;
        for (Key& key : track.keys) if (dragged.contains(&key.frame)) in_track.push_back(&key);
        if (!in_track.empty()) animation::drop_keys(track, in_track);
    });
}

void move_selected(Editor& editor, int frames) {
    Timeline& timeline = editor.timeline;
    timeline.dragged.clear();
    for (Row& row : all_rows(editor)) {
        for (const Mark& mark : row.marks) {
            if (mark.kind == MarkKind::summary || mark.until_the_end || !timeline.selected.contains(mark.frames.front())) continue;
            timeline.dragged.push_back(mark.frames.front());
        }
    }
    for (std::int32_t* frame : timeline.dragged) frames = std::max(frames, -*frame);
    for (std::int32_t* frame : timeline.dragged) *frame += frames;
    animation::keep_order(editor.scene);
    finish_move(editor);
    timeline.dragged.clear();
}

void copy(Editor& editor) {
    if (editor.selected_keys.empty()) return;
    editor.timeline.copied = animation::copy_keys(editor.scene, editor.selected_keys);
    editor.clipboard = {};  // the last thing that was copied is the one to paste
}

void paste(Editor& editor) {
    if (editor.timeline.copied.empty()) return;
    editor.playing = false;
    select_keys(editor, animation::paste_keys(editor.scene, editor.timeline.copied, editor.whole_frame(), editor.selected_object));
}

// ---------------------------------------------------------------- the rows

struct Place {
    float left, top, right, height;  // where the first row is on the screen, without the names, and how high one is
    float letter;
    const animation::TimeView& view;
    std::int32_t length;

    float x(double frame) const { return left + static_cast<float>(view.x_of(frame)); }
    double frame_at(float x) const { return view.frame_at(x - left); }
    float x(const Mark& mark) const { return x(mark.until_the_end ? length : *mark.frames.front()); }
};

struct Hit {
    const Row* row = nullptr;
    const Mark* mark = nullptr;
    const Bar* bar = nullptr;
};

// What is under the mouse. The closest key wins, and keys win from bars.
Hit find_hit(const std::vector<const Row*>& rows, const Place& place, ImVec2 mouse) {
    Hit hit;
    const auto number = static_cast<int>(std::floor((mouse.y - place.top) / place.height));
    if (number < 0 || number >= static_cast<int>(rows.size())) return hit;
    hit.row = rows[static_cast<std::size_t>(number)];
    float closest = 1;
    for (const Mark& mark : hit.row->marks) {
        const bool is_key = mark.kind == MarkKind::key || mark.kind == MarkKind::summary;
        float far = std::abs(place.x(mark) - mouse.x) / (place.letter * (is_key ? key_reach : edge_reach));
        if (!is_key) far = far < 1 ? 0.5f + far * 0.5f : far;  // a key on the edge of a bar is easier to get
        if (far < closest) closest = far, hit.mark = &mark;
    }
    if (hit.mark) return hit;
    for (const Bar& bar : hit.row->bars) {
        if (!bar.frames.empty() && mouse.x >= place.x(bar.from) && mouse.x <= place.x(bar.to)) hit.bar = &bar;
    }
    return hit;
}

void draw_mark(ImDrawList& draw, const Mark& mark, float x, float middle, float letter, bool selected, bool hovered) {
    const ImU32 color = selected ? key_selected : mark.color != 0 ? mark.color : key_color;
    if (mark.kind == MarkKind::start || mark.kind == MarkKind::end) {
        const float half = letter * 0.5f, wide = letter * (hovered || selected ? 0.24f : 0.15f), from = mark.kind == MarkKind::start ? x : x - wide;
        if (mark.until_the_end && !hovered) return;
        draw.AddRectFilled({from, middle - half}, {from + wide, middle + half}, hovered || selected ? color : IM_COL32(255, 255, 255, 120), 2);
        return;
    }
    const float r = letter * (mark.kind == MarkKind::summary ? 0.27f : 0.38f) * (hovered ? 1.25f : 1.0f);
    const auto diamond = [&](float size, ImU32 fill) { draw.AddQuadFilled({x, middle - size}, {x + size, middle}, {x, middle + size}, {x - size, middle}, fill); };
    diamond(r + std::max(1.5f, letter * 0.1f), key_outline);
    diamond(r, mark.kind == MarkKind::summary && !selected ? IM_COL32(168, 174, 186, 255) : color);
}

// Two rings: this waits for something else.
void draw_chain(ImDrawList& draw, float x, float middle, float letter) {
    const float wide = letter * 0.26f, high = letter * 0.17f;
    for (const float aside : {0.0f, wide * 1.35f}) {
        const ImVec2 a(x + aside, middle - high), b(x + aside + 2 * wide, middle + high);
        draw.AddRect(a, b, key_outline, high, 0, letter * 0.26f);
        draw.AddRect(a, b, chain_color, high, 0, letter * 0.11f);
    }
}

void draw_row(ImDrawList& draw, const Editor& editor, const Row& row, const Place& place, float top, const Hit& hovered, const std::set<const std::int32_t*>& linked) {
    const float middle = top + place.height / 2, half = place.letter * (row.is_child ? 0.36f : 0.42f);
    for (const Bar& bar : row.bars) {
        const float from = std::max(place.x(bar.from), place.left - 10), to = std::min(place.x(bar.to), place.right + 10);
        if (to <= from) continue;
        const bool bright = hovered.bar == &bar;
        const ImU32 fill = (bar.color & 0x00FFFFFFu) | (row.is_child ? 0x90000000u : bar.color == exists_color ? 0x50000000u : 0xA0000000u);
        draw.AddRectFilled({from, middle - half}, {to, middle + half}, fill, 3);
        if (bright) draw.AddRect({from, middle - half}, {to, middle + half}, IM_COL32(255, 255, 255, 130), 3);
    }
    if (row.track) {  // a line where something changes
        const Key* before = nullptr;
        for (const Key& key : row.track->keys) {
            if (before) {
                const float from = std::max(place.x(before->frame), place.left), to = std::min(place.x(key.frame), place.right);
                if (to > from) draw.AddLine({from, middle}, {to, middle}, before->value == key.value ? IM_COL32(255, 255, 255, 40) : IM_COL32(120, 170, 235, 190), before->value == key.value ? 1.0f : 3.0f);
            }
            before = &key;
        }
    }
    for (const Mark& mark : row.marks) {
        const float x = place.x(mark);
        if (x < place.left - place.letter || x > place.right + place.letter) continue;
        const bool selected = std::ranges::any_of(mark.frames, [&](const std::int32_t* frame) { return editor.timeline.selected.contains(frame); });
        draw_mark(draw, mark, x, middle, place.letter, selected, hovered.mark == &mark);
        const bool wide = !mark.name.empty();
        if (wide) draw.AddText({x + place.letter * 0.7f, middle - place.letter / 2}, selected ? key_selected : mark.color, mark.name.c_str());
        if (linked.contains(mark.frames.front())) draw_chain(draw, x + place.letter * (wide ? 1.1f : 0.65f) + (wide ? ImGui::CalcTextSize(mark.name.c_str()).x : 0), middle, place.letter);
    }
}

std::string time_text(const Editor& editor, double frame) {
    char text[64];
    std::snprintf(text, sizeof text, "Frame %d  (%.2f s)", static_cast<int>(std::lround(frame)), frame / editor.scene.frames_per_second);
    return text;
}

void add_to_selection(Timeline& timeline, const std::vector<std::int32_t*>& frames) {
    const ImGuiIO& io = ImGui::GetIO();
    const bool all = std::ranges::all_of(frames, [&](const std::int32_t* frame) { return timeline.selected.contains(frame); });
    if (io.KeyCtrl && all) {
        for (const std::int32_t* frame : frames) timeline.selected.erase(frame);
        return;
    }
    if (!io.KeyCtrl && !io.KeyShift && !all) timeline.selected.clear();  // a click on a selected one keeps the others
    timeline.selected.insert(frames.begin(), frames.end());
}

// The mouse went down on the rows.
void press(Editor& editor, const Hit& hit, const Place& place) {
    Timeline& timeline = editor.timeline;
    const ImGuiIO& io = ImGui::GetIO();
    timeline.pressed_at = io.MousePos;
    timeline.pressed_frame = place.frame_at(io.MousePos.x);
    timeline.pressed_y = io.MousePos.y - place.top;
    timeline.drag = TimelineDrag::pressed;
    timeline.dragged.clear();
    timeline.selected_before = timeline.selected;
    timeline.select_after = hit.row ? hit.row->id : 0;
    if (hit.mark) {
        add_to_selection(timeline, hit.mark->frames);
        for (const std::int32_t* frame : hit.mark->frames) if (!timeline.selected.contains(frame)) return;  // Ctrl took it away
        for (const std::int32_t* frame : timeline.selected) timeline.dragged.push_back(const_cast<std::int32_t*>(frame));
    } else if (hit.bar) {
        if (hit.bar->selects) {
            add_to_selection(timeline, hit.bar->frames);
            for (const std::int32_t* frame : timeline.selected) timeline.dragged.push_back(const_cast<std::int32_t*>(frame));
        } else {
            timeline.dragged = hit.bar->frames;
        }
    }
}

// On a key: go there. On a row with keys: add one.
void double_click(Editor& editor, const Hit& hit) {
    if (hit.mark) {
        editor.go_to(std::max(0, *hit.mark->frames.front()));
    } else if (hit.row && hit.row->track) {
        const auto frame = static_cast<std::int32_t>(std::lround(std::max(0.0, editor.timeline.pressed_frame)));
        Key& key = hit.row->track->set_key(frame, hit.row->track->at(frame));
        editor.timeline.selected = {&key.frame};
        editor.go_to(frame);
    }
}

void put_back(Timeline& timeline) {
    for (const auto& [frame, value] : timeline.before) *frame = value;
}

// Which things these frames belong to.
std::set<animation::Thing> things_of(Editor& editor, const std::set<const std::int32_t*>& frames) {
    std::set<animation::Thing> things;
    for (const animation::FrameOf& one : animation::all_frames(editor.scene)) if (frames.contains(one.frame)) things.insert(one.thing);
    return things;
}

// While something is dragged. Everything is counted from where it was at the beginning, so nothing adds up.
void move_dragged(Editor& editor, const Rows& rows, const Place& place) {
    Timeline& timeline = editor.timeline;
    put_back(timeline);
    editor.scene.links = editor.settled.links;
    const std::set<const std::int32_t*> dragged(timeline.dragged.begin(), timeline.dragged.end());
    const auto where = [&](std::int32_t frame) { return frame < 0 ? place.length : frame; };  // an end below 0 is the end of the film
    std::vector<std::int32_t> moving, targets{0, place.length, editor.whole_frame()};
    for (const std::int32_t* frame : timeline.dragged) moving.push_back(where(*frame));
    // Not to what comes along: that is always as far away as it is now.
    const std::set<animation::Thing> things = things_of(editor, dragged), followers = animation::followers_of(editor.scene, things);
    std::set<const std::int32_t*> coming;
    std::set<int> ids;
    for (const animation::FrameOf& one : animation::all_frames(editor.scene)) if (followers.contains(one.thing) || followers.contains({one.thing.id})) coming.insert(one.frame);
    for (const animation::Thing& thing : things) ids.insert(thing.id);
    for (const animation::Thing& thing : followers) ids.insert(thing.id);
    for (const Row& row : rows) {
        for (const Mark& mark : row.marks) {
            const std::int32_t* frame = mark.frames.front();
            if (row.shown && mark.kind != MarkKind::summary && !dragged.contains(frame) && !coming.contains(frame)) targets.push_back(where(*frame));
        }
    }
    for (const animation::Event& event : animation::events_of(editor.scene)) if (!ids.contains(event.id)) targets.push_back(static_cast<std::int32_t>(std::lround(event.frame)));
    const double moved = place.frame_at(ImGui::GetIO().MousePos.x) - timeline.pressed_frame;
    const double reach = ImGui::GetIO().KeyAlt ? 0 : place.letter * snap_reach / place.view.scale;
    animation::Snapped snapped = animation::snap(moved, moving, targets, reach);
    const std::int32_t first = std::ranges::min(moving);
    if (first + snapped.moved < 0) snapped = {.moved = -first, .to = 0};
    timeline.snapped_to = snapped.to;
    for (std::int32_t* frame : timeline.dragged) {
        const bool until_the_end = *frame < 0;
        const std::int32_t now = where(*frame) + snapped.moved;
        *frame = until_the_end && now >= place.length ? -1 : now;
    }
    animation::keep_order(editor.scene);
    animation::settle_links(editor.scene, editor.settled);
}

void show_context_menu(Editor& editor) {
    if (!ImGui::BeginPopup("timeline menu")) return;
    const bool keys = !editor.selected_keys.empty();
    if (ImGui::MenuItem("Copy", "Ctrl+C", false, keys)) copy(editor);
    if (ImGui::MenuItem("Paste at the red line", "Ctrl+V", false, !editor.timeline.copied.empty())) paste(editor);
    if (ImGui::MenuItem("Delete", "Delete", false, !editor.timeline.selected.empty())) delete_selected(editor);
    ImGui::Separator();
    if (ImGui::BeginMenu("Easing", keys)) {
        for (int i = 0; i < static_cast<int>(animation::EaseKind::count); ++i) {
            const auto kind = static_cast<animation::EaseKind>(i);
            if (ImGui::MenuItem(animation::ease_names[static_cast<std::size_t>(i)], nullptr, editor.selected_keys.front()->ease.kind == kind)) {
                for (Key* key : editor.selected_keys) key->ease.kind = kind;
            }
        }
        ImGui::EndMenu();
    }
    // Everything that is selected, from the first to the last.
    const std::set<animation::Thing> chosen = things_of(editor, editor.timeline.selected);
    std::vector<animation::Thing> things(chosen.begin(), chosen.end());
    std::ranges::stable_sort(things, {}, [&](const animation::Thing& thing) { return span_of(editor.scene, thing)->start; });
    if (things.size() > 1) {
        if (ImGui::MenuItem("Link them to the first one")) {
            int linked = 0;
            for (const animation::Thing& thing : things | std::views::drop(1)) linked += link(editor.scene, thing, {things.front()});
            editor.message = linked > 0 ? "Linked: when " + moment_name(editor, {things.front()}) + " moves, they go along" : "Not linked: the first one already waits for the others";
        }
    } else if (ImGui::BeginMenu("Link to", !things.empty())) {
        show_link_choice(editor, things.front());
        ImGui::EndMenu();
    }
    const bool is_linked = std::ranges::any_of(things, [&](const animation::Thing& thing) { return link_of(editor.scene, thing) != nullptr; });
    if (ImGui::MenuItem("Let go of the link", nullptr, false, is_linked)) for (const animation::Thing& thing : things) unlink(editor.scene, thing);
    ImGui::Separator();
    if (ImGui::MenuItem("Go to this frame", "Double-click", false, !editor.timeline.selected.empty())) editor.go_to(std::max(0, **editor.timeline.selected.begin()));
    ImGui::EndPopup();
}

void show_names(Editor& editor, const std::vector<const Row*>& rows, ImVec2 corner, float width, const Place& place) {
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    Timeline& timeline = editor.timeline;
    ImGui::SetCursorScreenPos(corner);
    ImGui::InvisibleButton("names", {width, std::max(1.0f, place.height * static_cast<float>(rows.size()))});
    const bool over = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    draw.PushClipRect(corner, {corner.x + width - 4, corner.y + 1e6f}, true);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& row = *rows[i];
        const float top = corner.y + place.height * static_cast<float>(i), middle = top + place.height / 2, em = place.letter;
        const bool here = over && mouse.y >= top && mouse.y < top + place.height;
        const bool chosen = row.id != 0 && (row.id == editor.selected_object || editor.others.contains(row.id)) && !row.is_child;
        draw.AddRectFilled({corner.x, top + 1}, {corner.x + width, top + place.height}, chosen ? ImGui::GetColorU32(ImGuiCol_Header) : here && row.id ? ImGui::GetColorU32(ImGuiCol_HeaderHovered) : row.is_child ? row_back : object_back);
        const bool on_arrow = here && row.can_open && mouse.x < corner.x + em * 1.5f;
        if (row.can_open) {
            const float x = corner.x + em * 0.75f, r = em * 0.26f;
            const ImU32 color = ImGui::GetColorU32(on_arrow ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            if (row.is_open) draw.AddTriangleFilled({x - r, middle - r * 0.6f}, {x + r, middle - r * 0.6f}, {x, middle + r * 0.8f}, color);
            else draw.AddTriangleFilled({x - r * 0.6f, middle - r}, {x + r * 0.8f, middle}, {x - r * 0.6f, middle + r}, color);
        }
        draw.AddText({corner.x + em * (row.is_child ? 2.3f : 1.5f), middle - em / 2}, ImGui::GetColorU32(row.is_child ? ImGuiCol_TextDisabled : ImGuiCol_Text), row.name.c_str());
        if (!here || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) continue;
        if (on_arrow) {
            (row.is_open ? timeline.opened : timeline.closed).erase(row.id);
            (row.is_open ? timeline.closed : timeline.opened).insert(row.id);
        } else if (row.is_child) {  // all keys of this row
            if (!ImGui::GetIO().KeyShift && !ImGui::GetIO().KeyCtrl) timeline.selected.clear();
            for (const Mark& mark : row.marks) if (!mark.until_the_end) timeline.selected.insert(mark.frames.front());
        } else if (row.id != 0) {
            editor.select(row.id);
        }
    }
    draw.PopClipRect();
}

void show_rows(Editor& editor, float names, float left, float right) {
    Timeline& timeline = editor.timeline;
    const Rows rows = all_rows(editor);
    std::vector<const Row*> shown;
    std::set<const std::int32_t*> exist;
    for (const Row& row : rows) {
        if (row.shown) shown.push_back(&row);
        for (const Mark& mark : row.marks) exist.insert(mark.frames.begin(), mark.frames.end());
    }
    for (const animation::FrameOf& one : animation::all_frames(editor.scene)) exist.insert(one.frame);
    std::erase_if(timeline.selected, [&](const std::int32_t* frame) { return !exist.contains(frame); });
    if (std::ranges::any_of(timeline.dragged, [&](const std::int32_t* frame) { return !exist.contains(frame); }) ||
        std::ranges::any_of(timeline.before, [&](const auto& one) { return !exist.contains(one.first); })) {  // it was removed meanwhile
        timeline.dragged.clear();
        timeline.before.clear();
        timeline.drag = TimelineDrag::none;
    }

    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize();
    const Place place{left, corner.y, right, std::round(em * row_height), em, timeline.view, editor.scene.length};
    const float all = place.height * static_cast<float>(shown.size());
    show_names(editor, shown, corner, names, place);

    const float low = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
    ImGui::SetCursorScreenPos({left - em * 0.5f, corner.y});
    ImGui::InvisibleButton("rows", {std::max(1.0f, right - left + em), std::max({1.0f, all, low - corner.y - ImGui::GetStyle().WindowPadding.y})});
    const bool over = ImGui::IsItemHovered();
    const Hit hit = over && (timeline.drag == TimelineDrag::none) ? find_hit(shown, place, io.MousePos) : Hit{};

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        press(editor, hit, place);
        timeline.pressed_twice = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    }
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        if (hit.mark && !std::ranges::all_of(hit.mark->frames, [&](const std::int32_t* frame) { return timeline.selected.contains(frame); })) {
            timeline.selected = {hit.mark->frames.begin(), hit.mark->frames.end()};
        }
        tell_selection(editor);
        ImGui::OpenPopup("timeline menu");
    }

    if (timeline.drag == TimelineDrag::pressed && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3)) {
        timeline.drag = timeline.dragged.empty() ? TimelineDrag::box : TimelineDrag::frames;
        timeline.before.clear();
        for (const Row& row : rows) for (const Mark& mark : row.marks) for (std::int32_t* frame : mark.frames) timeline.before[frame] = *frame;
        for (const animation::FrameOf& one : animation::all_frames(editor.scene)) timeline.before[one.frame] = *one.frame;
        if (timeline.drag == TimelineDrag::frames) editor.playing = false;
    }
    const bool moving = timeline.drag == TimelineDrag::frames;
    if (moving) move_dragged(editor, rows, place);
    if (timeline.drag == TimelineDrag::box) {
        // From where it began, also if the rows were scrolled since then.
        const float x0 = place.x(timeline.pressed_frame), y0 = place.top + timeline.pressed_y;
        const ImVec2 a(std::min(x0, io.MousePos.x), std::min(y0, io.MousePos.y)), b(std::max(x0, io.MousePos.x), std::max(y0, io.MousePos.y));
        timeline.selected = io.KeyShift || io.KeyCtrl ? timeline.selected_before : std::set<const std::int32_t*>{};
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const float middle = place.top + place.height * (static_cast<float>(i) + 0.5f);
            if (middle < a.y || middle > b.y) continue;
            for (const Mark& mark : shown[i]->marks) {
                const bool is_edge = !shown[i]->is_child && (mark.kind == MarkKind::start || mark.kind == MarkKind::end);  // when an object exists is not a key
                if (mark.until_the_end || is_edge || place.x(mark) < a.x || place.x(mark) > b.x) continue;
                for (const std::int32_t* frame : mark.frames) {
                    if (io.KeyCtrl) timeline.selected.erase(frame);
                    else timeline.selected.insert(frame);
                }
            }
        }
    }

    // Now draw it, with the new frames.
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect({left - em * 0.5f, ImGui::GetWindowPos().y}, {right + em * 0.5f, low}, true);
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const float top = place.top + place.height * static_cast<float>(i);
        draw.AddRectFilled({left - em, top + 1}, {right + em, top + place.height}, shown[i]->is_child ? row_back : object_back);
    }
    const double fps = editor.scene.frames_per_second;
    const std::int32_t step = animation::label_step(timeline.view.scale, em * 4, fps);
    for (std::int32_t frame = static_cast<std::int32_t>(timeline.view.first) / step * step; place.x(frame) <= right; frame += step) {
        draw.AddLine({place.x(frame), corner.y}, {place.x(frame), low}, frame % std::max(1, static_cast<int>(std::lround(fps))) == 0 ? strong_grid : grid);
    }
    if (place.x(place.length) < right + em) draw.AddRectFilled({place.x(place.length), ImGui::GetWindowPos().y}, {right + em, low}, after_film);
    // Bars were made before the drag moved their ends.
    const Rows moved_rows = moving ? all_rows(editor) : Rows{};
    std::set<const std::int32_t*> linked;
    for (const animation::Link& link : editor.scene.links) linked.insert(animation::start_of(editor.scene, {link.id, link.part}));
    for (const animation::Marker& marker : editor.scene.markers) {
        const float x = place.x(marker.frame);
        draw.AddLine({x, ImGui::GetWindowPos().y}, {x, low}, (color_of(marker) & 0x00FFFFFFu) | 0x60000000u, 1.0f);
    }
    std::size_t number = 0;
    for (const Row& row : moving ? moved_rows : rows) {
        if (!row.shown) continue;
        draw_row(draw, editor, row, place, place.top + place.height * static_cast<float>(number++), hit, linked);
    }
    if (moving && timeline.snapped_to) draw.AddLine({place.x(*timeline.snapped_to), ImGui::GetWindowPos().y}, {place.x(*timeline.snapped_to), low}, snap_line, 1.5f);
    draw.AddLine({place.x(editor.frame), ImGui::GetWindowPos().y}, {place.x(editor.frame), low}, playhead, std::max(1.5f, em * 0.1f));
    if (timeline.drag == TimelineDrag::box) {
        const ImVec2 a(place.x(timeline.pressed_frame), place.top + timeline.pressed_y);
        draw.AddRectFilled({std::min(a.x, io.MousePos.x), std::min(a.y, io.MousePos.y)}, {std::max(a.x, io.MousePos.x), std::max(a.y, io.MousePos.y)}, IM_COL32(59, 125, 221, 50));
        draw.AddRect({std::min(a.x, io.MousePos.x), std::min(a.y, io.MousePos.y)}, {std::max(a.x, io.MousePos.x), std::max(a.y, io.MousePos.y)}, IM_COL32(120, 170, 240, 200));
    }
    draw.PopClipRect();

    // What the mouse can do here.
    if (moving) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        const std::int32_t* one = timeline.dragged.front();
        const std::int32_t was = timeline.before.contains(timeline.dragged.front()) ? timeline.before.at(timeline.dragged.front()) : 0;
        if (*one >= 0 && was >= 0) ImGui::SetTooltip("%s   %+d", time_text(editor, *one).c_str(), *one - was);
        else ImGui::SetTooltip("Until the film ends");
    } else if (hit.mark) {
        ImGui::SetMouseCursor(hit.mark->kind == MarkKind::key || hit.mark->kind == MarkKind::summary ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_ResizeEW);
        std::string more = hit.mark->kind == MarkKind::summary && hit.mark->frames.size() > 1 ? "\nMoves all keys on this frame" : "";
        for (const animation::Link& link : editor.scene.links) if (animation::start_of(editor.scene, {link.id, link.part}) == hit.mark->frames.front()) more += "\n" + link_text(editor, link);
        ImGui::SetTooltip("%s%s", hit.mark->until_the_end ? "Until the film ends" : time_text(editor, *hit.mark->frames.front()).c_str(),
                          more.c_str());
    } else if (hit.bar) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }

    if (moving && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        cancel_timeline_drag(editor);
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && (moving || timeline.drag == TimelineDrag::box || timeline.drag == TimelineDrag::pressed)) {
        if (moving) {
            finish_move(editor);
            editor.settled = editor.scene;
        } else if (timeline.drag == TimelineDrag::pressed) {  // only a click
            const std::set<const std::int32_t*> selected = timeline.selected;
            if (timeline.select_after != 0) editor.select(timeline.select_after);  // this forgets what is selected
            if (!timeline.dragged.empty() || io.KeyCtrl || io.KeyShift) timeline.selected = selected;
            else timeline.selected.clear();
            if (timeline.pressed_twice) double_click(editor, find_hit(shown, place, timeline.pressed_at));
        }
        timeline.drag = TimelineDrag::none;
    }
    if (timeline.drag == TimelineDrag::none) {
        timeline.dragged.clear();
        timeline.before.clear();
        timeline.snapped_to.reset();
    }
    tell_selection(editor);
    show_context_menu(editor);
}

// ---------------------------------------------------------------- around the rows

// The numbers above the rows. Click or drag to move the red line.
void show_ruler(Editor& editor, float left, float right) {
    Timeline& timeline = editor.timeline;
    const float em = ImGui::GetFontSize(), height = std::round(em * 1.5f);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({left - em * 0.5f, corner.y});
    ImGui::InvisibleButton("ruler", {std::max(1.0f, right - left + em), height});
    const bool active = ImGui::IsItemActive(), activated = ImGui::IsItemActivated(), hovered = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        editor.go_to(timeline.view.frame_at(ImGui::GetIO().MousePos.x - left));
        ImGui::OpenPopup("ruler menu");
    }
    if (ImGui::BeginPopup("ruler menu")) {
        for (const char* id : {"marker", "time"}) command_item(editor, id);
        ImGui::EndPopup();
    }
    const auto x_of = [&](double frame) { return left + static_cast<float>(timeline.view.x_of(frame)); };
    if (activated) timeline.drag = TimelineDrag::playhead;
    if (active) {
        double frame = timeline.view.frame_at(ImGui::GetIO().MousePos.x - left);
        if (ImGui::GetIO().KeyShift) {  // to the closest key
            const double reach = em / timeline.view.scale;
            frame += animation::snap(0, {static_cast<std::int32_t>(std::lround(frame))}, animation::moments(editor.scene, editor.selected_object), reach).moved;
        }
        editor.go_to(frame);
    } else if (timeline.drag == TimelineDrag::playhead) {
        timeline.drag = TimelineDrag::none;
    }
    if (hovered && !active) ImGui::SetTooltip("%s", time_text(editor, std::clamp(timeline.view.frame_at(ImGui::GetIO().MousePos.x - left), 0.0, static_cast<double>(editor.scene.length))).c_str());

    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const float bottom = corner.y + height;
    draw.PushClipRect({left - em * 0.5f, corner.y}, {right + em * 0.5f, bottom}, true);
    draw.AddRectFilled({left - em, corner.y}, {right + em, bottom}, ImGui::GetColorU32(ImGuiCol_FrameBg));
    const double fps = editor.scene.frames_per_second;
    const int second = std::max(1, static_cast<int>(std::lround(fps)));
    const std::int32_t step = animation::label_step(timeline.view.scale, em * 4, fps);
    const std::int32_t small = step % 5 == 0 ? step / 5 : step;
    for (std::int32_t frame = static_cast<std::int32_t>(timeline.view.first) / step * step; x_of(frame) <= right; frame += small) {
        const bool labelled = frame % step == 0;
        draw.AddLine({x_of(frame), bottom - em * (labelled ? 0.45f : 0.22f)}, {x_of(frame), bottom}, ImGui::GetColorU32(ImGuiCol_TextDisabled, labelled ? 0.9f : 0.45f));
        if (!labelled) continue;
        char text[32];
        std::snprintf(text, sizeof text, "%d", frame);
        draw.AddText({x_of(frame) + em * 0.25f, corner.y + em * 0.1f}, ImGui::GetColorU32(ImGuiCol_Text, frame % second == 0 ? 1.0f : 0.6f), text);
        if (frame == 0 || frame % second != 0) continue;
        const float after = x_of(frame) + em * 0.55f + ImGui::CalcTextSize(text).x;
        std::snprintf(text, sizeof text, "%ds", frame / second);
        draw.AddText({after, corner.y + em * 0.1f}, ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.8f), text);
    }
    for (const animation::Marker& marker : editor.scene.markers) {  // a small flag
        const float at = x_of(marker.frame);
        draw.AddLine({at, corner.y}, {at, bottom}, color_of(marker), 1.5f);
        draw.AddTriangleFilled({at, corner.y}, {at + em * 0.6f, corner.y + em * 0.3f}, {at, corner.y + em * 0.6f}, color_of(marker));
    }
    const float x = x_of(editor.frame), r = em * 0.42f;
    draw.AddRectFilled({x - r, bottom - em * 1.0f}, {x + r, bottom - r}, playhead, 3);
    draw.AddTriangleFilled({x - r, bottom - r - 1}, {x + r, bottom - r - 1}, {x, bottom}, playhead);
    draw.PopClipRect();
    ImGui::SetCursorScreenPos({corner.x, bottom + 1});
}

// The whole film, and the part that is shown. Drag the part to move, and its ends to zoom.
void show_overview(Editor& editor, float left, float right) {
    static int part = 0;  // -1 and 1: an end
    animation::TimeView& view = editor.timeline.view;
    const float em = ImGui::GetFontSize(), height = em * 0.7f, width = right - left;
    const ImVec2 corner(left, ImGui::GetCursorScreenPos().y + em * 0.2f);
    ImGui::SetCursorScreenPos(corner);
    ImGui::InvisibleButton("overview", {std::max(1.0f, width), height});
    const double all = editor.scene.length, seen = width / view.scale;
    const float from = left + static_cast<float>(view.first / all) * width, to = std::min(right, left + static_cast<float>((view.first + seen) / all) * width);
    const float mouse = ImGui::GetIO().MousePos.x, grip = std::min(em * 0.6f, (to - from) / 3);
    const int under = mouse < from + grip ? -1 : mouse > to - grip ? 1 : 0;
    if (ImGui::IsItemActivated()) {
        const bool outside = mouse < from - grip || mouse > to + grip;
        part = outside ? 0 : under;
        if (outside) view.move((mouse - left) / width * all - seen / 2 - view.first, width, editor.scene.length);
    }
    const bool active = ImGui::IsItemActive();
    if (active) {
        const double moved = ImGui::GetIO().MouseDelta.x / width * all;
        if (part == 0) view.move(moved, width, editor.scene.length);
        else if (moved != 0) view.zoom(seen / std::max(seen + moved * part, 1.0), part < 0 ? width : 0, width, editor.scene.length);
    }
    if ((active ? part : under) != 0 && (active || ImGui::IsItemHovered())) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilled(corner, {right, corner.y + height}, IM_COL32(18, 20, 24, 255), height / 2);
    draw.AddRectFilled({from, corner.y}, {std::max(to, from + height), corner.y + height}, ImGui::GetColorU32(active || ImGui::IsItemHovered() ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered), height / 2);
    const float x = left + static_cast<float>(editor.frame / all) * width;
    draw.AddLine({x, corner.y}, {x, corner.y + height}, playhead, 1.5f);
}

void show_buttons(Editor& editor) {
    const float gap = ImGui::GetFontSize() * 1.2f, near = ImGui::GetStyle().ItemInnerSpacing.x;
    if (ui::icon_button("first", ui::Icon::first, "To the start (Home)")) editor.go_to(0);
    ImGui::SameLine(0, near);
    if (ui::icon_button("previous key", ui::Icon::previous_key, "To the key before (Ctrl+Left)")) jump_to_key(editor, false);
    ImGui::SameLine(0, near);
    if (ui::icon_button("previous", ui::Icon::previous, "One frame back (Left)")) editor.go_to(editor.whole_frame() - 1);
    ImGui::SameLine(0, near);
    if (ui::icon_button("play", editor.playing ? ui::Icon::pause : ui::Icon::play, editor.playing ? "Pause (Space)" : "Play (Space)", true)) {
        if (editor.playing) editor.go_to(editor.frame);
        else editor.playing = true;
    }
    ImGui::SameLine(0, near);
    if (ui::icon_button("next", ui::Icon::next, "One frame further (Right)")) editor.go_to(editor.whole_frame() + 1);
    ImGui::SameLine(0, near);
    if (ui::icon_button("next key", ui::Icon::next_key, "To the next key (Ctrl+Right)")) jump_to_key(editor, true);
    ImGui::SameLine(0, near);
    if (ui::icon_button("last", ui::Icon::last, "To the end (End)")) editor.go_to(editor.scene.length);

    ImGui::SameLine(0, gap);
    const float numbers = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%.2f s", editor.frame / editor.scene.frames_per_second);
    ImGui::SameLine(0, gap);
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), numbers + ImGui::GetFontSize() * 4.5f));  // the numbers do not push the rest around
    ImGui::TextDisabled("Frame");
    ImGui::SameLine(0, near);
    int shown_frame = editor.whole_frame();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
    if (ImGui::DragInt("##frame", &shown_frame, 0.5f, 0, editor.scene.length)) editor.go_to(shown_frame);
    ImGui::SetItemTooltip("Drag, or double-click to type a frame");
    ImGui::SameLine(0, near);
    ImGui::TextDisabled("of");
    ImGui::SameLine(0, near);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
    if (ImGui::DragInt("##length", &editor.scene.length, 1.0f, 10, 100000)) editor.scene.length = std::clamp(editor.scene.length, 10, 100000);
    ImGui::SetItemTooltip("How long the film is");
    ImGui::SameLine(0, gap);
    if (ImGui::Checkbox("Show all keys", &editor.show_all_rows)) {
        editor.timeline.opened.clear();
        editor.timeline.closed.clear();
    }
    ImGui::SetItemTooltip("Of every object, and not only of the selected one");
    ImGui::SameLine(0, gap);
    if (ImGui::Button("Fit")) editor.timeline.view.whole_film = true;
    ImGui::SetItemTooltip("Show the whole film (F)");
    ImGui::SameLine();
    ui::help("Drag a key, a bar, or an end of a bar. They jump to other keys and to the red line; hold Alt to stop that.\n"
             "Draw a box to select many keys. Shift or Ctrl selects more. Escape puts back what you are dragging.\n"
             "Double-click a row to add a key. Ctrl+C and Ctrl+V copy keys to the red line.\n"
             "M sets a marker. Right-click two selected things to link them: then they move together.\n"
             "Ctrl+scroll zooms, Shift+scroll or the middle button moves. All keys are in Help (F1).");
}

void use_keyboard(Editor& editor) {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || editor.timeline.drag != TimelineDrag::none) return;
    for (const bool forward : {false, true}) {
        if (io.KeyAlt && !editor.timeline.selected.empty() && ImGui::IsKeyPressed(forward ? ImGuiKey_RightArrow : ImGuiKey_LeftArrow)) move_selected(editor, (forward ? 1 : -1) * (io.KeyShift ? 10 : 1));
    }
}

void use_wheel(Editor& editor, float left, float right) {
    ImGuiIO& io = ImGui::GetIO();
    animation::TimeView& view = editor.timeline.view;
    const double width = right - left;
    if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) return;
    if (io.KeyCtrl && io.MouseWheel != 0) view.zoom(std::pow(1.25, io.MouseWheel), io.MousePos.x - left, width, editor.scene.length);
    const float aside = io.KeyShift && !io.KeyCtrl && io.MouseWheel != 0 ? -io.MouseWheel : -io.MouseWheelH;
    if (aside != 0) view.move(aside * width * 0.12 / view.scale, width, editor.scene.length);
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0)) view.move(-io.MouseDelta.x / view.scale, width, editor.scene.length);
}

}  // namespace

bool cancel_timeline_drag(Editor& editor) {
    Timeline& timeline = editor.timeline;
    if (timeline.drag != TimelineDrag::frames) return false;
    put_back(timeline);
    editor.scene.links = editor.settled.links;
    animation::keep_order(editor.scene);
    timeline.drag = TimelineDrag::none;
    timeline.dragged.clear();
    timeline.before.clear();
    timeline.snapped_to.reset();
    return true;
}

void jump_to_key(Editor& editor, bool forward) {
    const auto moments = animation::moments(editor.scene, editor.selected_object);
    if (const auto frame = animation::next_moment(moments, editor.whole_frame(), forward)) editor.go_to(*frame);
}

bool timeline_command(Editor& editor, TimelineCommand command) {
    const bool focused = editor.timeline.focused;
    if (command == TimelineCommand::paste) {  // whatever was copied last
        if (editor.timeline.copied.empty()) return false;
        paste(editor);
    } else if (!focused || editor.timeline.drag != TimelineDrag::none) {
        return focused;
    } else if (command == TimelineCommand::copy) {
        if (editor.selected_keys.empty()) return false;
        copy(editor);
    } else if (command == TimelineCommand::remove) {
        delete_selected(editor);
    } else if (command == TimelineCommand::focus) {
        editor.timeline.view.whole_film = true;
    } else {
        for (const Row& row : all_rows(editor)) if (row.shown && row.track) for (const Mark& mark : row.marks) editor.timeline.selected.insert(mark.frames.front());
    }
    tell_selection(editor);
    return true;
}

void show_timeline(Editor& editor) {
    Timeline& timeline = editor.timeline;
    timeline.focused = false;
    if (!ImGui::Begin("Timeline", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();
        return;
    }
    timeline.focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    show_buttons(editor);

    const float em = ImGui::GetFontSize(), start = ImGui::GetCursorScreenPos().x, width = ImGui::GetContentRegionAvail().x;
    if (timeline.names <= 0) timeline.names = usual_names;
    const float names = std::clamp(timeline.names * em, em * 5, std::max(em * 5, width * 0.5f));
    const float left = start + names + em * 0.8f, right = std::max(left + 20, start + width - ImGui::GetStyle().ScrollbarSize - em * 0.8f);
    timeline.view.update(right - left, editor.scene.length);
    use_wheel(editor, left, right);

    // Go along with the red line, and with the mouse when it drags something out of the window.
    const ImGuiIO& io = ImGui::GetIO();
    const bool drags = timeline.drag == TimelineDrag::frames || timeline.drag == TimelineDrag::box || timeline.drag == TimelineDrag::playhead;
    if (drags) {
        const float out = io.MousePos.x > right ? io.MousePos.x - right : io.MousePos.x < left ? io.MousePos.x - left : 0;
        if (out != 0 && !timeline.view.whole_film) timeline.view.move(std::clamp(out / em, -8.0f, 8.0f) * io.DeltaTime * 6 * em / timeline.view.scale, right - left, editor.scene.length);
    } else if (editor.frame != timeline.shown_frame) {
        timeline.view.show(editor.frame, right - left, editor.scene.length);
    }
    timeline.shown_frame = editor.frame;

    const float top = ImGui::GetCursorScreenPos().y;
    show_ruler(editor, left, right);
    const float overview = em * 1.1f, height = ImGui::GetContentRegionAvail().y - overview;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, back);
    const ImGuiWindowFlags wheel = io.KeyCtrl || io.KeyShift ? ImGuiWindowFlags_NoScrollWithMouse : 0;
    if (ImGui::BeginChild("all rows", {0, std::max(em, height)}, 0, wheel)) {
        if (drags && timeline.drag != TimelineDrag::playhead) {  // up and down as well
            const float low = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
            if (timeline.drag == TimelineDrag::box && io.MousePos.y > low) ImGui::SetScrollY(ImGui::GetScrollY() + em * 20 * io.DeltaTime);
            if (timeline.drag == TimelineDrag::box && io.MousePos.y < ImGui::GetWindowPos().y) ImGui::SetScrollY(ImGui::GetScrollY() - em * 20 * io.DeltaTime);
        }
        show_rows(editor, names, left, right);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    show_overview(editor, left, right);

    // Between the names and the rows is a line that can be dragged.
    ImGui::SetCursorScreenPos({start + names - em * 0.2f, top});
    ImGui::InvisibleButton("names width", {em * 0.45f, em * 1.5f});
    if (ImGui::IsItemActive()) timeline.names = std::clamp((io.MousePos.x - start) / em, 5.0f, std::max(5.0f, width * 0.5f / em));
    if (ImGui::IsItemActive() || ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    ImGui::GetWindowDrawList()->AddRectFilled({start + names, top}, {start + names + 2, top + em * 1.5f}, ImGui::GetColorU32(ImGui::IsItemHovered() || ImGui::IsItemActive() ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator));

    use_keyboard(editor);
    ImGui::End();
}
