// What the preview shows for the selected group: its way, the pins at both ends, and everyone's place.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "group_render.hpp"

using animation::Group;
using animation::Object;
using animation::Value;

namespace {

constexpr float pin_height = 30.0f;
constexpr ImU32 start_color = IM_COL32(120, 215, 130, 255);
constexpr ImU32 goal_color = IM_COL32(255, 130, 110, 255);
constexpr ImU32 stop_color = IM_COL32(250, 200, 110, 255);
constexpr ImU32 dark = IM_COL32(8, 12, 18, 220);

struct Screen {
    SkMatrix matrix;
    ImVec2 corner;
    float scale;

    ImVec2 at(const Value& place) const {
        const SkPoint point = matrix.mapPoint({place[0], place[1]});
        return ImVec2(corner.x + point.x() * scale, corner.y + point.y() * scale);
    }
};

float distance(ImVec2 a, ImVec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

void draw_pin(ImDrawList& draw, ImVec2 foot, const char* label, ImU32 color) {
    const ImVec2 text = ImGui::CalcTextSize(label);
    const ImVec2 middle(foot.x, foot.y - pin_height);
    draw.AddLine(foot, middle, dark, 4.0f);
    draw.AddLine(foot, middle, color, 2.0f);
    draw.AddCircleFilled(foot, 3.5f, color);
    const ImVec2 low(middle.x - text.x / 2 - 7, middle.y - text.y / 2 - 3), high(middle.x + text.x / 2 + 7, middle.y + text.y / 2 + 3);
    draw.AddRectFilled(low, high, dark, 5);
    draw.AddRect(low, high, color, 5, 1.5f);
    draw.AddText(ImVec2(low.x + 7, low.y + 3), color, label);
}

void draw_place(ImDrawList& draw, ImVec2 point, int number, ImU32 color, bool by_hand) {
    draw.AddCircleFilled(point, 8.0f, by_hand ? color : dark);
    draw.AddCircle(point, 8.0f, color, 0, 1.5f);
    const std::string label = std::to_string(number);
    const ImVec2 size = ImGui::CalcTextSize(label.c_str());
    draw.AddText(ImVec2(point.x - size.x / 2, point.y - size.y / 2), by_hand ? IM_COL32(10, 14, 20, 255) : color, label.c_str());
}

bool shows_goal_places(const Group& group) { return group.after == animation::AfterArrival::stand || group.after == animation::AfterArrival::explode; }

// Then nobody has a place of their own at that end: they come out of it, or are gone.
bool has_base(const Editor& editor, const Group& group, bool goal) {
    const Object* path = editor.scene.path_of(group.follows);
    return (goal ? path ? path->path.to_base : group.to_base : path ? path->path.from_base : group.from_base) != 0;
}

// The handle under the mouse. The places come first: they are small, and the pins can be grabbed higher up.
Handle find_handle(const Editor& editor, const Group& group, const Screen& screen, ImVec2 mouse) {
    const auto march = march_of(editor.assets, editor.scene, group);
    const float size = group_size(editor.scene, group, editor.frame);
    Handle best;
    float closest = 10.0f;
    const auto look = [&](HandleKind kind, int number, ImVec2 place) {
        const float far = distance(place, mouse);
        if (far < closest) {
            closest = far;
            best = {kind, number};
        }
    };
    const auto look_at_pin = [&](HandleKind kind, int number, const Value& foot) {
        const ImVec2 point = screen.at(foot);
        look(kind, number, ImVec2(point.x + std::clamp(mouse.x - point.x, -15.0f, 15.0f), point.y - pin_height));
    };
    for (int i = 0; i < group.count; ++i) {
        if (shows_goal_places(group) && !has_base(editor, group, true)) look(HandleKind::goal_place, i, screen.at(march->end_place(i, size)));
        if (!has_base(editor, group, false)) look(HandleKind::start_place, i, screen.at(march->start_place(i, size)));
    }
    if (editor.scene.path_of(group.follows)) return best;  // the path decides the rest
    look_at_pin(HandleKind::from, 0, group.from);
    look_at_pin(HandleKind::to, 0, group.to);
    for (std::size_t i = 0; i < group.via.size(); ++i) look_at_pin(HandleKind::via, static_cast<int>(i), group.via[i]);
    return best;
}

void move_by(Value& place, SkVector moved) {
    place[0] += moved.x();
    place[1] += moved.y();
}

}  // namespace

void move_handle(Group& group, Handle handle, SkVector moved) {
    switch (handle.kind) {
        case HandleKind::none:
        case HandleKind::path_point: break;
        // The places that were set by hand keep their distance to the others.
        case HandleKind::from:
            move_by(group.from, moved);
            for (auto& [member, place] : group.from_places) move_by(place, moved);
            break;
        case HandleKind::to:
            move_by(group.to, moved);
            for (auto& [member, place] : group.to_places) move_by(place, moved);
            break;
        case HandleKind::via:
            if (handle.number < static_cast<int>(group.via.size())) move_by(group.via[static_cast<std::size_t>(handle.number)], moved);
            break;
        case HandleKind::start_place:
            if (const auto place = group.from_places.find(handle.number); place != group.from_places.end()) move_by(place->second, moved);
            break;
        case HandleKind::goal_place:
            if (const auto place = group.to_places.find(handle.number); place != group.to_places.end()) move_by(place->second, moved);
            break;
    }
}

bool place_click(Editor& editor, SkPoint point) {
    Object* object = editor.object();
    if (object && editor.placing == Placing::path) {
        add_path_point(editor, *object, point);
        return true;
    }
    if (object && editor.placing == Placing::object) {
        editor.placing = Placing::none;
        if (const auto inverse = parent_matrix(editor.scene, *object, editor.frame).invert()) {
            const SkPoint place = inverse->mapPoint(point);
            object->track(animation::Property::position).set(editor.whole_frame(), {place.x(), place.y()});
            keep_on_ground(editor, object->id);
            if (!editor.scene.on_board(*object) && !editor.scene.leader(*object)) {
                // Near an edge it belongs to that edge, also when the film gets another size.
                const auto side = [](float part) { return part < 0.33f ? 0.0f : part > 0.67f ? 1.0f : 0.5f; };
                editor.scene.set_anchor(*object, side(point.x() / static_cast<float>(editor.scene.width)), side(point.y() / static_cast<float>(editor.scene.height)));
            }
        }
        return true;
    }
    Group* group = editor.group();
    if (!group || editor.placing == Placing::none) return false;
    const std::optional<SkMatrix> inverse = group_matrix(editor.scene, editor.frame).invert();
    if (!inverse) return false;
    const SkPoint place = inverse->mapPoint(point);
    keep_on_ground(editor, group->id);
    const auto move_to = [&](HandleKind kind, const Value& now) { move_handle(*group, {kind, 0}, {place.x() - now[0], place.y() - now[1]}); };
    switch (editor.placing) {
        case Placing::from:
            attach_end(editor, group->from_base, 0, point);
            move_to(HandleKind::from, group->from);
            editor.placing = Placing::to;
            break;
        case Placing::to:
            attach_end(editor, group->to_base, group->from_base, point);
            move_to(HandleKind::to, group->to);
            editor.placing = Placing::none;
            break;
        case Placing::via:
            group->via.push_back({place.x(), place.y()});
            editor.placing = Placing::none;
            break;
        default: return false;
    }
    return true;
}

bool drag_handles(Editor& editor, ImVec2 corner, float scale) {
    Group* group = editor.group();
    if (!group || !editor.show_guides) return false;
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        editor.handle = find_handle(editor, *group, {group_matrix(editor.scene, editor.frame), corner, scale}, ImGui::GetIO().MousePos);
        if (editor.handle.kind != HandleKind::none) editor.go_to(editor.frame);
    }
    if (editor.handle.kind == HandleKind::none) return false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const HandleKind kind = std::exchange(editor.handle, {}).kind;
        // The foot of the pin counts, and not the mouse, which holds it higher up.
        const auto foot = [&](const Value& place) { return group_matrix(editor.scene, editor.frame).mapPoint({place[0], place[1]}); };
        if (kind == HandleKind::from) attach_end(editor, group->from_base, group->to_base, foot(group->from));
        if (kind == HandleKind::to) attach_end(editor, group->to_base, group->from_base, foot(group->to));
        return true;
    }
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const ImVec2 total = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
        const auto march = march_of(editor.assets, editor.scene, *group);
        const float size = group_size(editor.scene, *group, editor.frame);
        // From now on this place is set by hand.
        if (editor.handle.kind == HandleKind::goal_place) group->to_places.try_emplace(editor.handle.number, march->end_place(editor.handle.number, size));
        if (editor.handle.kind == HandleKind::start_place) group->from_places.try_emplace(editor.handle.number, march->start_place(editor.handle.number, size));
        const float map_scale = group_matrix(editor.scene, editor.frame).getScaleX() * scale;
        move_handle(*group, editor.handle, {total.x / map_scale, total.y / map_scale});
        keep_on_ground(editor, group->id);
    }
    return true;
}

void draw_handles(Editor& editor, ImVec2 corner, float scale) {
    const Group* group = editor.group();
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    if (group && editor.show_guides) {
        const Screen screen{group_matrix(editor.scene, editor.frame), corner, scale};
        const auto march = march_of(editor.assets, editor.scene, *group);
        const float size = group_size(editor.scene, *group, editor.frame);
        for (int i = 0; i <= 100; ++i) draw.PathLineTo(screen.at(march->way(i / 100.0)));
        draw.PathStroke(IM_COL32(255, 255, 255, 110), 1.5f);
        if (march->is_cut_off()) {  // where they would have to go
            for (const animation::Spot& spot : march->missing_way()) draw.PathLineTo(screen.at({spot.x, spot.y}));
            draw.PathStroke(IM_COL32(255, 80, 70, 230), 2.5f);
        }
        for (int i = 0; i < group->count; ++i) {
            if (!has_base(editor, *group, false)) draw_place(draw, screen.at(march->start_place(i, size)), i + 1, start_color, group->from_places.contains(i));
            if (shows_goal_places(*group) && !has_base(editor, *group, true)) draw_place(draw, screen.at(march->end_place(i, size)), i + 1, goal_color, group->to_places.contains(i));
        }
        const bool own_way = !editor.scene.path_of(group->follows);
        for (std::size_t i = 0; own_way && i < group->via.size(); ++i) draw_pin(draw, screen.at(group->via[i]), ("Stop " + std::to_string(i + 1)).c_str(), stop_color);
        if (own_way) draw_pin(draw, screen.at(group->from), "From", start_color);
        if (own_way) draw_pin(draw, screen.at(group->to), "To", goal_color);
    }
    if (editor.selected_object == 0 || editor.placing == Placing::none) return;
    const char* text = editor.placing == Placing::from ? "Click where they come from (Esc to stop)"
                       : editor.placing == Placing::to ? "Click where they go to (Esc to stop)"
                       : editor.placing == Placing::path ? "Click the points of the path, one after another (Esc when it is done)"
                       : editor.placing == Placing::object ? "Click where it should be (Esc to stop)"
                                                       : "Click a place they should pass on the way (Esc to stop)";
    const ImVec2 text_size = ImGui::CalcTextSize(text);
    const ImVec2 low(corner.x + (static_cast<float>(editor.scene.width) * scale - text_size.x) / 2 - 14, corner.y + 12);
    draw.AddRectFilled(low, ImVec2(low.x + text_size.x + 28, low.y + text_size.y + 14), IM_COL32(10, 14, 24, 235), 6);
    draw.AddText(ImVec2(low.x + 14, low.y + 7), stop_color, text);
}
