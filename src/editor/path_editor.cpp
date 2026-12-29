// Paths: the graph of their speed, their Inspector, and their points in the preview.
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "group_render.hpp"

using animation::Object;
using animation::Path;
using animation::Shape;
using animation::SpeedPoint;
using animation::Value;

namespace {

constexpr ImU32 orange = IM_COL32(250, 180, 82, 255);
constexpr float highest_speed = 3.0f;

const std::array<std::pair<const char*, std::vector<SpeedPoint>>, 5>& presets() {
    static const std::array<std::pair<const char*, std::vector<SpeedPoint>>, 5> all{{
        {"Steady", {{0, 1}, {1, 1}}},
        {"Soft", {{0, 0}, {0.25f, 1.3f}, {0.75f, 1.3f}, {1, 0}}},
        {"Faster", {{0, 0.2f}, {1, 2.5f}}},
        {"Slower", {{0, 2.5f}, {1, 0.1f}}},
        {"Stop", {{0, 1}, {0.35f, 1}, {0.45f, 0}, {0.6f, 0}, {0.7f, 1}, {1, 1}}},
    }};
    return all;
}

}  // namespace

void show_speed_graph(Editor& editor, Object& object) {
    Path& path = object.path;
    std::vector<SpeedPoint>& points = path.speed.points;
    if (points.size() < 2) points = {{0, 1}, {1, 1}};
    ImGui::PushID("speed graph");
    const ImVec2 size(std::max(140.0f, ImGui::GetContentRegionAvail().x), ImGui::GetFontSize() * 8);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const auto to_screen = [&](float time, float speed) { return ImVec2(corner.x + time * size.x, corner.y + (1 - speed / highest_speed) * (size.y - 6) + 3); };
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float mouse_time = std::clamp((mouse.x - corner.x) / size.x, 0.0f, 1.0f);
    const float mouse_speed = std::clamp((1 - (mouse.y - corner.y - 3) / (size.y - 6)) * highest_speed, 0.0f, highest_speed);

    ImGui::InvisibleButton("graph", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    int near = -1;
    float closest = 10.0f;
    for (int i = 0; i < static_cast<int>(points.size()); ++i) {
        const ImVec2 place = to_screen(points[static_cast<std::size_t>(i)].time, points[static_cast<std::size_t>(i)].speed);
        if (const float far = std::hypot(place.x - mouse.x, place.y - mouse.y); far < closest) {
            closest = far;
            near = i;
        }
    }
    const int last = static_cast<int>(points.size()) - 1;
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        editor.speed_point = near;
        if (near < 0) {  // a click on an empty place makes a new point, which can be dragged at once
            const auto after = std::ranges::find_if(points, [&](const SpeedPoint& point) { return point.time > mouse_time; });
            editor.speed_point = static_cast<int>(after - points.begin());
            points.insert(after, {mouse_time, mouse_speed});
        }
    } else if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && near > 0 && near < last) {
        points.erase(points.begin() + near);
        editor.speed_point = -1;
    }
    if (!ImGui::IsItemActive()) editor.speed_point = -1;
    if (editor.speed_point >= 0 && editor.speed_point < static_cast<int>(points.size()) && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const auto index = static_cast<std::size_t>(editor.speed_point);
        points[index].speed = mouse_speed;
        // The first and the last one stay at the ends, and none can pass another.
        if (index > 0 && index + 1 < points.size()) points[index].time = std::clamp(mouse_time, points[index - 1].time + 0.005f, points[index + 1].time - 0.005f);
    }
    ImGui::SetItemTooltip("Up is faster. Click to add a point, drag to move it, right-click to remove it.\nThey always arrive in time: only the way they spend the time changes");

    ImDrawList& draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilled(corner, ImVec2(corner.x + size.x, corner.y + size.y), ImGui::GetColorU32(ImGuiCol_FrameBg), 4);
    for (const float speed : {1.0f, 2.0f}) draw.AddLine(to_screen(0, speed), to_screen(1, speed), ImGui::GetColorU32(ImGuiCol_Border));
    constexpr int steps = 120;
    for (int i = 0; i < steps; ++i) {
        const float a = static_cast<float>(i) / steps, b = static_cast<float>(i + 1) / steps;
        const ImVec2 left = to_screen(a, path.speed.speed_at(a)), right = to_screen(b, path.speed.speed_at(b));
        draw.AddQuadFilled(left, right, to_screen(b, 0), to_screen(a, 0), IM_COL32(250, 180, 82, 45));
        draw.AddLine(left, right, orange, 2.0f);
    }
    for (const SpeedPoint& point : points) draw.AddCircleFilled(to_screen(point.time, point.speed), 5.0f, IM_COL32(120, 200, 255, 255));
    const double now = (editor.frame - path.depart) / std::max(1, path.arrive - path.depart);
    if (now >= 0 && now <= 1) {
        const auto x = corner.x + static_cast<float>(now) * size.x;
        draw.AddLine(ImVec2(x, corner.y), ImVec2(x, corner.y + size.y), IM_COL32(255, 90, 80, 220), 1.5f);
    }
    for (std::size_t i = 0; i < presets().size(); ++i) {
        if (i > 0) ImGui::SameLine(0, 4);
        if (ImGui::SmallButton(presets()[i].first)) points = presets()[i].second;
    }
    ImGui::PopID();
}

void show_path(Editor& editor, Object& object) {
    Path& path = object.path;
    if (ui::section("Points")) {
        if (ImGui::Button(editor.placing == Placing::path ? "Done" : "Add points")) editor.placing = editor.placing == Placing::path ? Placing::none : Placing::path;
        ImGui::SetItemTooltip("Click in the preview to add points to the end");
        ImGui::SameLine();
        ImGui::Text("%d points", static_cast<int>(path.points.size()));
        ui::hint("Drag a point to move it, double-click the line to add one in between, Ctrl+click a point to remove it.");
        ImGui::Checkbox("Round corners", &path.rounded);
        ImGui::Checkbox("Back to the start", &path.closed);
        const auto domain = has_ground(editor) ? animation::domain_of_path(editor.scene, object, body_of) : std::nullopt;
        if (editor.scene.on_board(object)) {
            show_base_choice(editor, "Out of", path.from_base, "(its first point)");
            show_base_choice(editor, "Into", path.to_base, "(its last point)");
            if (path.to_base == path.from_base) path.to_base = 0;
            if (path.from_base != 0 || path.to_base != 0) ui::hint("Whatever travels on it comes out of the base, or drives into it. The path moves with the base.");
        }
        if (domain && ImGui::Button("Fix the path")) fix_path(editor, object.id);
        if (domain) ImGui::SetItemTooltip(*domain == animation::Domain::land ? "Puts new points around the water. Those parts are red in the preview" : "Puts new points around the land. Those parts are red in the preview");
    }
    if (ui::section("Travel")) {
        if (ImGui::DragInt(ui::field("Leaves at"), &path.depart, 0.25f, 0, 100000)) path.arrive = std::max(path.arrive, path.depart + 1);
        if (ImGui::DragInt(ui::field("Arrives at"), &path.arrive, 0.25f, 1, 100000)) path.arrive = std::max(path.arrive, path.depart + 1);
        int after = static_cast<int>(path.after);
        if (ImGui::Combo(ui::field("Then"), &after, animation::after_last_names.data(), 3)) path.after = static_cast<animation::AfterLast>(after);
        ImGui::TextDisabled("Speed along the path");
        show_speed_graph(editor, object);
    }
    if (ui::section("Who follows it")) {
        int let_go = 0, added = 0;
        for (const Object& other : editor.scene.objects) {
            if (other.follows != object.id) continue;
            ImGui::PushID(other.id);
            if (ImGui::SmallButton("Let go")) let_go = other.id;
            ImGui::SameLine();
            ImGui::TextUnformatted(other.name.c_str());
            ImGui::PopID();
        }
        for (animation::Group& group : editor.scene.groups) {
            if (group.follows != object.id) continue;
            ImGui::PushID(group.id);
            if (ImGui::SmallButton("Let go")) group.follows = 0;
            ImGui::SameLine();
            ImGui::TextUnformatted(group.name.c_str());
            ImGui::PopID();
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##add follower", "Add...")) {
            for (const Object& other : editor.scene.objects) {
                if (other.follows == object.id || !editor.scene.can_follow(other.id, object.id)) continue;
                ImGui::PushID(other.id);
                if (ImGui::Selectable(other.name.c_str())) added = other.id;
                ImGui::PopID();
            }
            for (animation::Group& group : editor.scene.groups) {
                if (group.follows == object.id || !editor.scene.on_board(object)) continue;
                ImGui::PushID(group.id);
                if (ImGui::Selectable(group.name.c_str())) group.follows = object.id;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (Object* other = editor.scene.find(let_go)) editor.scene.follow(*other, 0, editor.frame);
        if (Object* other = editor.scene.find(added)) follow_path(editor, *other, object.id);
    }
    if (!ui::section("Line in the film", false)) return;
    int line = static_cast<int>(path.line);
    if (ImGui::Combo(ui::field("Line"), &line, animation::path_line_names.data(), static_cast<int>(animation::path_line_names.size()))) path.line = static_cast<animation::PathLine>(line);
    if (path.line != animation::PathLine::hidden) {
        ImGui::DragFloat(ui::field("Width"), &object.outline, std::max(0.01f, object.outline * 0.02f), 0.01f, 10000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp);
    }
}

void follow_path(Editor& editor, Object& object, int path) {
    editor.scene.follow(object, path, editor.frame);
    editor.forget_selection();  // its position keys are gone
    if (object.shape == Shape::unit) object.face_travel = true;
}

// ---------------------------------------------------------------- in the preview

namespace {

ImVec2 screen_point(const SkMatrix& matrix, ImVec2 corner, float scale, const Value& point) {
    const SkPoint place = matrix.mapPoint({point[0], point[1]});
    return ImVec2(corner.x + place.x() * scale, corner.y + place.y() * scale);
}

int find_point(const Path& path, const SkMatrix& matrix, ImVec2 corner, float scale) {
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    int best = -1;
    float closest = 10.0f;
    for (std::size_t i = 0; i < path.points.size(); ++i) {
        const ImVec2 place = screen_point(matrix, corner, scale, path.points[i]);
        if (const float far = std::hypot(place.x - mouse.x, place.y - mouse.y); far < closest) {
            closest = far;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// Puts a new point on the line, between the two that it lies between.
bool insert_point(Path& path, const SkMatrix& matrix, SkPoint point, float reach) {
    if (path.points.size() < 2) return false;
    const auto curve = animation::curve_of(path);
    double part = 0;
    float closest = reach;
    for (int i = 0; i <= 1000; ++i) {
        const Value place = curve->at(i / 1000.0);
        if (const float far = (matrix.mapPoint({place[0], place[1]}) - point).length(); far < closest) {
            closest = far;
            part = i / 1000.0;
        }
    }
    if (closest >= reach) return false;
    // How far along the line every point is. They come one after another.
    double from = 0;
    std::size_t index = 1;
    for (; index < path.points.size(); ++index) {
        double best = 1;
        float nearest = std::numeric_limits<float>::max();
        for (int i = static_cast<int>(from * 1000); i <= 1000; ++i) {
            const Value place = curve->at(i / 1000.0);
            const float far = std::hypot(place[0] - path.points[index][0], place[1] - path.points[index][1]);
            if (far < nearest) {
                nearest = far;
                best = i / 1000.0;
            }
        }
        if (best > part) break;
        from = best;
    }
    path.points.insert(path.points.begin() + static_cast<std::ptrdiff_t>(index), curve->at(part));
    return true;
}

}  // namespace

void add_path_point(Editor& editor, Object& object, SkPoint point) {
    Path& path = object.path;
    if (editor.scene.on_board(object)) {
        if (path.points.empty()) attach_end(editor, path.from_base, 0, point);
        else attach_end(editor, path.to_base, path.from_base, point);
        if (path.to_base != 0) editor.placing = Placing::none;  // that is its end
    }
    if (path.points.empty()) {  // the path turns and grows around its first point
        if (const auto inverse = parent_matrix(editor.scene, object, editor.frame).invert()) {
            const SkPoint place = inverse->mapPoint(point);
            object.track(animation::Property::position).base = {place.x(), place.y()};
            path.points.push_back({});
        }
    } else if (const auto inverse = world_matrix(editor.scene, object, editor.frame).invert()) {
        const SkPoint place = inverse->mapPoint(point);
        path.points.push_back({place.x(), place.y()});
    }
}

bool drag_path(Editor& editor, ImVec2 corner, float scale) {
    Object* object = editor.object();
    if (!object || object->shape != Shape::path || !editor.show_guides) return false;
    Path& path = object->path;
    const SkMatrix matrix = world_matrix(editor.scene, *object, editor.frame);
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const int number = find_point(path, matrix, corner, scale);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (number >= 0 && ImGui::GetIO().KeyCtrl) {
            if (path.points.size() > 2) path.points.erase(path.points.begin() + number);
            return true;
        }
        if (number >= 0) editor.handle = {HandleKind::path_point, number};
        else if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && insert_point(path, matrix, {(mouse.x - corner.x) / scale, (mouse.y - corner.y) / scale}, 10 / scale)) return true;
    }
    if (editor.handle.kind != HandleKind::path_point) return false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const int number = std::exchange(editor.handle, {}).number, last = static_cast<int>(path.points.size()) - 1;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const SkPoint point{(mouse.x - corner.x) / scale, (mouse.y - corner.y) / scale};
        if (editor.scene.on_board(*object) && number == 0) attach_end(editor, path.from_base, path.to_base, point);
        else if (editor.scene.on_board(*object) && number == last) attach_end(editor, path.to_base, path.from_base, point);
        return true;
    }
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && editor.handle.number < static_cast<int>(path.points.size())) {
        const ImVec2 total = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
        if (const auto inverse = matrix.invert()) {
            const SkVector moved = inverse->mapVector(total.x / scale, total.y / scale);
            Value& point = path.points[static_cast<std::size_t>(editor.handle.number)];
            point[0] += moved.x();
            point[1] += moved.y();
        }
    }
    return true;
}

void draw_paths(Editor& editor, ImVec2 corner, float scale) {
    if (!editor.show_guides) return;
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    for (const Object& object : editor.scene.objects) {
        if (object.shape != Shape::path || object.path.points.empty() || !object.exists_at(editor.frame)) continue;
        const bool selected = object.id == editor.selected_object;
        const SkMatrix matrix = world_matrix(editor.scene, object, editor.frame);
        const auto curve = animation::curve_of(object.path);
        for (int i = 0; i <= 300; ++i) draw.PathLineTo(screen_point(matrix, corner, scale, curve->at(i / 300.0)));
        draw.PathStroke(selected ? IM_COL32(120, 200, 255, 230) : IM_COL32(120, 200, 255, 90), selected ? 2.0f : 1.5f);
        const auto draw_wrong_parts = [&] {
            // Where those who follow it cannot go.
            if (const auto domain = has_ground(editor) ? animation::domain_of_path(editor.scene, object, body_of) : std::nullopt) {
                const animation::IsLand is_land = land_of(editor.assets);
                for (int i = 0; i < 300; ++i) {
                    const Value middle = editor.scene.from_object(object, curve->at((i + 0.5) / 300), editor.frame);
                    if (is_land(middle[0], middle[1]) == (*domain == animation::Domain::land)) continue;
                    draw.AddLine(screen_point(matrix, corner, scale, curve->at(i / 300.0)), screen_point(matrix, corner, scale, curve->at((i + 1) / 300.0)), IM_COL32(255, 80, 70, 255), selected ? 4.0f : 2.5f);
                }
            }
        };
        if (!selected) {
            draw_wrong_parts();
            continue;
        }
        // A dot for every few frames: dots far apart mean fast.
        const int time = std::max(1, object.path.arrive - object.path.depart);
        const int step = std::max(1, time / 60);
        for (int frame = 0; frame <= time; frame += step) {
            draw.AddCircleFilled(screen_point(matrix, corner, scale, curve->at(object.path.speed.distance_at(static_cast<double>(frame) / time))), 2.5f, orange);
        }
        draw_wrong_parts();
        for (std::size_t i = 0; i < object.path.points.size(); ++i) {
            const ImVec2 place = screen_point(matrix, corner, scale, object.path.points[i]);
            draw.AddCircleFilled(place, 6.5f, IM_COL32(10, 14, 20, 255));
            draw.AddCircleFilled(place, 5.0f, i == 0 ? IM_COL32(120, 215, 130, 255) : IM_COL32(120, 200, 255, 255));
        }
    }
}
