#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "group_render.hpp"
#include "map.hpp"
#include "render.hpp"

using animation::Object;
using animation::Property;
using animation::Track;
using animation::Value;

namespace {

// Dragging moves the object. If its position has keys, that sets a key on this frame.
void drag_object(Editor& editor, Object& object, SkVector moved) {
    // The position is measured in the coordinates of the parent or the map.
    const std::optional<SkMatrix> to_parent = parent_matrix(editor.scene, object, editor.frame).invert();
    if (!to_parent) return;
    moved = to_parent->mapVector(moved.x(), moved.y());

    Track& position = object.track(Property::position);
    Value value = position.at(editor.whole_frame());
    value[0] += moved.x();
    value[1] += moved.y();
    position.set(editor.whole_frame(), value);
}

SkPoint to_map(const Editor& editor, SkPoint point) {
    const std::optional<SkMatrix> inverse = map_matrix(editor.scene, editor.frame).invert();
    return inverse ? inverse->mapPoint(point) : SkPoint{};
}

std::string region_at(const Editor& editor, SkPoint point) {
    const int index = editor.assets.world->region_at(to_map(editor, point));
    return index < 0 ? "" : editor.assets.world->regions[static_cast<std::size_t>(index)].id;
}

// The wheel zooms and the right button drags.
void steer_camera(Editor& editor, SkPoint point, float scale) {
    animation::Camera camera = editor.scene.camera_at(editor.whole_frame());
    const float wheel = ImGui::GetIO().MouseWheel;
    if (ImGui::IsItemHovered() && wheel != 0.0f) {
        // The place under the mouse stays under the mouse.
        const double before = camera.zoom;
        camera.zoom = std::clamp(camera.zoom * std::pow(1.2, wheel), 1.0, 5000.0);
        const double x = point.x() - editor.scene.width / 2.0, y = point.y() - editor.scene.height / 2.0;
        camera.x += x / before - x / camera.zoom;
        camera.y += y / before - y / camera.zoom;
        editor.last_scroll = ImGui::GetTime();
    } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f)) {
        const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Right, 0.0f);
        if (moved.x == 0.0f && moved.y == 0.0f) return;
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Right);
        camera.x -= moved.x / scale / camera.zoom;
        camera.y -= moved.y / scale / camera.zoom;
    } else {
        return;
    }
    move_camera(editor, camera.x, camera.y, camera.zoom);
}

}  // namespace

// The outline of the selected country or region.
static void draw_map_choice(const Editor& editor, ImVec2 corner, float scale) {
    const warera::World& world = *editor.assets.world;
    const animation::MapLayer& map = editor.scene.map;
    std::vector<bool> inside;
    for (const warera::Region& region : world.regions) {
        inside.push_back(editor.map_choice.region.empty() ? map.owner_at(region.id, region.owner, editor.frame) == *editor.map_choice.country
                                                          : region.id == editor.map_choice.region);
    }
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect(corner, ImVec2(corner.x + static_cast<float>(editor.scene.width) * scale, corner.y + static_cast<float>(editor.scene.height) * scale), true);
    const SkMatrix matrix = map_matrix(editor.scene, editor.frame);
    for (const warera::Border& border : world.level_for(editor.scene.camera_at(editor.frame).zoom).borders) {
        const bool a = inside[static_cast<std::size_t>(border.a)], b = border.b >= 0 && inside[static_cast<std::size_t>(border.b)];
        if (a == b) continue;
        for (const SkPoint& map_point : border.points) {
            const SkPoint place = matrix.mapPoint(map_point);
            draw.PathLineTo(ImVec2(corner.x + place.x() * scale, corner.y + place.y() * scale));
        }
        draw.PathStroke(IM_COL32(255, 255, 255, 255), 2.0f);
    }
    draw.PopClipRect();
}

// In place of the map while there is none: what is going on, and what to do about it.
static void show_missing_map(Editor& editor, ImVec2 corner, ImVec2 size) {
    const WorldWindow& window = editor.world_window;
    if (editor.assets.world || (!window.wants_map && editor.scene.map.world.empty() && !window.download.running())) return;
    std::string text = "Loading War Era's map...";
    if (!window.download.running()) {
        text = window.download.error.empty() ? "The map of this project is not on this computer."
                                             : "The map could not be loaded: " + window.download.error;
    }
    const ImVec2 text_size = ImGui::CalcTextSize(text.c_str());
    const ImVec2 middle(corner.x + size.x / 2, corner.y + size.y / 2);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(middle.x - text_size.x / 2 - 20, middle.y - 14 - text_size.y),
                                              ImVec2(middle.x + text_size.x / 2 + 20, middle.y + 28 + ImGui::GetFrameHeight()), IM_COL32(10, 14, 24, 230), 8);
    ImGui::SetCursorScreenPos(ImVec2(middle.x - text_size.x / 2, middle.y - text_size.y));
    ImGui::TextUnformatted(text.c_str());
    if (window.download.running()) return;
    ImGui::SetCursorScreenPos(ImVec2(middle.x - ImGui::GetFontSize() * 5, middle.y + 14));
    if (ui::main_button("Pull the map now", ImVec2(ImGui::GetFontSize() * 10, 0))) pull_world(editor);
}

void show_preview(Editor& editor, ImTextureID picture) {
    ImGui::Begin("Preview");
    ImGui::Checkbox("Guides", &editor.show_guides);
    ImGui::SetItemTooltip("The box around the selected object and the path of its keys");

    if (const Object* camera = editor.object(); camera && camera->shape == animation::Shape::camera) {
        ImGui::SameLine();
        if (ImGui::Checkbox(("Look through " + camera->name).c_str(), &editor.looks_through_selected)) editor.go_to(editor.frame);
        ImGui::SetItemTooltip("Otherwise you see the film, with the camera it uses at this frame");
    } else if (const Object* live = editor.scene.live_camera(editor.frame)) {
        ImGui::SameLine(0, 20);
        ImGui::TextDisabled("Camera: %s", live->name.c_str());
    }
    ImGui::SameLine();
    ui::help("Click: select. Drag: move.\nScroll: zoom the camera. Drag with the right button: move the camera.\nClick a country once for all of it, and again, or double-click, for one region.");
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const float scale = std::max(0.01f, std::min(space.x / editor.scene.width, space.y / editor.scene.height));
    const ImVec2 size(editor.scene.width * scale, editor.scene.height * scale);
    ImVec2 corner = ImGui::GetCursorScreenPos();
    corner.x += std::max(0.0f, std::floor((space.x - size.x) / 2));  // in the middle
    corner.y += std::max(0.0f, std::floor((space.y - size.y) / 2));
    ImGui::SetCursorScreenPos(corner);
    ImGui::Image(picture, size);
    ImGui::SetCursorScreenPos(corner);
    ImGui::SetNextItemAllowOverlap();  // for the button of show_missing_map()
    ImGui::InvisibleButton("picture", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const SkPoint point{(mouse.x - corner.x) / scale, (mouse.y - corner.y) / scale};  // in the picture
    const bool has_map = editor.assets.world && editor.scene.map.shown;
    const bool painting = has_map && editor.world_window.paint;
    if (has_map) steer_camera(editor, point, scale);

    // First the things of the selected group, which lie on top of everything.
    const bool clicked = ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool placed = clicked && place_click(editor, point);
    const bool busy = placed || (!painting && (drag_handles(editor, corner, scale) || drag_path(editor, corner, scale)));
    if (placed) editor.go_to(editor.frame);
    if (clicked && !busy) {
        editor.go_to(editor.frame);
        int chosen = painting ? 0 : object_at(editor.assets.typeface, editor.scene, editor.frame, point);
        if (chosen == 0 && !painting) chosen = group_at(editor.assets, editor.scene, editor.frame, point);
        editor.select(chosen);
        if (has_map && !painting && chosen == 0) {
            const std::string region = region_at(editor, point);
            std::string owner;
            if (const int index = editor.assets.world->region_index(region); index >= 0) {
                owner = editor.scene.map.owner_at(region, editor.assets.world->regions[static_cast<std::size_t>(index)].owner, editor.frame);
            }
            editor.map_choice.click(region, owner, ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left));
        }
        if (chosen != 0 || editor.map_choice.country) show_tab("Inspector");
    }
    if (painting && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        // The mouse can jump over a small region between two frames, so look along its way.
        const ImVec2 step = ImGui::GetIO().MouseDelta;
        const int looks = ImGui::IsMouseClicked(ImGuiMouseButton_Left) ? 0 : static_cast<int>(std::hypot(step.x, step.y) / 3.0f);
        for (int i = 0; i <= looks; ++i) {
            const float back = looks == 0 ? 0.0f : static_cast<float>(i) / static_cast<float>(looks) / scale;
            give_region(editor, region_at(editor, {point.x() - step.x * back, point.y() - step.y * back}),
                        editor.world_window.new_owner);
        }
    }

    Object* object = editor.object();
    // The threshold keeps a plain click from nudging the object or adding a key.
    if (object && object->shape != animation::Shape::camera && !painting && !busy && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const ImVec2 total = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
        drag_object(editor, *object, {total.x / scale, total.y / scale});
    }

    if (has_map && editor.show_guides && editor.map_choice.country) draw_map_choice(editor, corner, scale);
    if (object && object->shape != animation::Shape::camera && editor.show_guides && object->exists_at(editor.frame)) {
        ImDrawList& draw = *ImGui::GetWindowDrawList();
        draw.PushClipRect(corner, ImVec2(corner.x + size.x, corner.y + size.y), true);
        const auto to_screen = [&](SkPoint point) {
            return ImVec2(corner.x + point.x() * scale, corner.y + point.y() * scale);
        };

        // The path, with a dot on every frame: dots far apart mean fast.
        const Track& position = object->track(Property::position);
        if (position.keys.size() >= 2 && object->follows == 0) {
            const SkMatrix parent = parent_matrix(editor.scene, *object, editor.frame);
            const auto point_at = [&](std::int32_t frame) {
                const Value value = position.at(frame);
                return to_screen(parent.mapPoint({value[0], value[1]}));
            };
            const std::int32_t last = std::min(position.keys.back().frame, editor.scene.length);
            for (std::int32_t frame = position.keys.front().frame; frame <= last; ++frame) {
                draw.AddCircleFilled(point_at(frame), 1.8f, IM_COL32(250, 180, 82, 200));
            }
            for (const animation::Key& key : position.keys) {
                const ImVec2 point = to_screen(parent.mapPoint({key.value[0], key.value[1]}));
                draw.AddNgonFilled(point, 6.0f, IM_COL32(250, 180, 82, 255), 4);
            }
        }

        std::array<ImVec2, 4> corners;
        std::ranges::transform(object_corners(editor.assets.typeface, editor.scene, *object, editor.frame), corners.begin(),
                               to_screen);
        for (int i = 0; i < 4; ++i) draw.AddLine(corners[i], corners[(i + 1) % 4], IM_COL32(120, 200, 255, 255), 1.5f);
        // Seen from far away, things on the board are tiny. This shows where it is.
        const float width = std::hypot(corners[1].x - corners[0].x, corners[1].y - corners[0].y);
        if (width < 18 && object->shape != animation::Shape::path) {
            const ImVec2 middle((corners[0].x + corners[2].x) / 2, (corners[0].y + corners[2].y) / 2);
            draw.AddCircle(middle, 16, IM_COL32(120, 200, 255, 255), 0, 2.0f);
            draw.AddText(ImVec2(middle.x + 22, middle.y - 8), IM_COL32(180, 220, 255, 255), "Scroll here to come closer");
        }
        draw.PopClipRect();
    }
    ImGui::GetWindowDrawList()->PushClipRect(corner, ImVec2(corner.x + size.x, corner.y + size.y), true);
    if (has_map) draw_cameras(editor, corner, scale);
    draw_paths(editor, corner, scale);
    draw_handles(editor, corner, scale);
    ImGui::GetWindowDrawList()->PopClipRect();
    show_missing_map(editor, corner, size);
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) editor.removes_selected = true;
    ImGui::End();
}
