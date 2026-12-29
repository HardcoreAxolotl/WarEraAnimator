// Cameras, and the keys of the timeline's "Camera" row that choose which one the film looks through.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::Camera;
using animation::CameraCut;
using animation::Object;
using animation::Property;
using animation::Shape;

ImU32 camera_color(const Editor& editor, int camera) {
    constexpr ImU32 colors[]{IM_COL32(92, 158, 220, 255), IM_COL32(230, 150, 70, 255), IM_COL32(150, 190, 90, 255), IM_COL32(200, 110, 180, 255), IM_COL32(90, 190, 180, 255), IM_COL32(215, 95, 90, 255)};
    std::size_t number = 0;
    for (const Object& object : editor.scene.objects) {
        if (object.id == camera) break;
        if (object.shape == Shape::camera) ++number;
    }
    return colors[number % std::size(colors)];
}

void add_camera(Editor& editor) {
    int number = 1;
    for (const Object& object : editor.scene.objects) number += object.shape == Shape::camera;
    const Camera now = editor.scene.camera_at(editor.frame);
    Object& camera = editor.scene.add(Shape::camera, "Camera " + std::to_string(number));
    camera.view.base = now.value();
    if (editor.add_at) {  // it looks at the mouse
        const SkPoint middle = map_place(editor, *editor.add_at);
        camera.view.base = Camera{.x = middle.x(), .y = middle.y(), .zoom = now.zoom}.value();
        editor.add_at.reset();
    }
    editor.free_view.reset();
    editor.select(camera.id);
    editor.go_to(editor.frame);
    editor.looks_through_selected = true;  // so it can be moved at once
    show_tab("Inspector");
}

bool move_camera(Editor& editor, double x, double y, double zoom) {
    editor.go_to(editor.frame);
    const Object* live = editor.scene.live_camera(editor.frame);
    if (!live) live = &editor.scene.add(Shape::camera, "Camera 1");  // the first move makes the first camera
    Object& camera = *editor.scene.find(live->id);
    const Camera before = editor.scene.view_of(camera, editor.whole_frame());
    const Camera shown = editor.scene.camera_at(editor.whole_frame());
    if (editor.scene.leader(camera)) {  // only its distance to the thing it follows can change
        animation::Track& position = camera.track(Property::position);
        animation::Value offset = position.at(editor.whole_frame());
        offset[0] += static_cast<float>((x - shown.x) * animation::map_units);
        offset[1] += static_cast<float>((y - shown.y) * animation::map_units);
        if (zoom == shown.zoom) position.set(editor.whole_frame(), offset);
        x = shown.x;
        y = shown.y;
    }
    // While the film flies from one camera to the next, the picture is not what this camera sees. So it gets the
    // same change, and not the same place.
    x += before.x - shown.x;
    y += before.y - shown.y;
    zoom *= before.zoom / shown.zoom;
    camera.view.set(editor.whole_frame(), Camera{.x = x, .y = y, .zoom = zoom}.value());
    return true;
}

void cut_to(Editor& editor, int camera) {
    editor.go_to(editor.frame);
    const std::int32_t frame = editor.whole_frame();
    const auto here = std::ranges::find(editor.scene.cuts, frame, &CameraCut::frame);
    if (here != editor.scene.cuts.end()) here->camera = camera;
    else editor.scene.cuts.push_back({.frame = frame, .camera = camera});
}

static bool choose_camera(const Editor& editor, const char* label, int& chosen) {
    const Object* now = editor.scene.find(chosen);
    if (!ImGui::BeginCombo(ui::field(label), now ? now->name.c_str() : "(choose)")) return false;
    bool changed = false;
    for (const Object& object : editor.scene.objects) {
        if (object.shape != Shape::camera) continue;
        ImGui::PushID(object.id);
        ui::color_dot(camera_color(editor, object.id));
        if (ImGui::Selectable(object.name.c_str(), object.id == chosen)) {
            chosen = object.id;
            changed = true;
        }
        ImGui::PopID();
    }
    ImGui::EndCombo();
    return changed;
}

void show_cut(Editor& editor, CameraCut& cut) {
    choose_camera(editor, "Camera", cut.camera);
    ImGui::DragInt(ui::field("Fly there"), &cut.fly, 0.25f, 0, 10000, cut.fly == 0 ? "at once" : "%d frames", ImGuiSliderFlags_AlwaysClamp);
}

void show_cuts(Editor& editor) {
    const Object* live = editor.scene.live_camera(editor.frame);
    int chosen = live ? live->id : 0;
    if (live && choose_camera(editor, "Film uses", chosen)) cut_to(editor, chosen);
    ImGui::SetItemTooltip("Choosing another one adds a key to the Camera row of the timeline, at the playhead");
    if (ImGui::Button("New camera")) add_camera(editor);
    ImGui::SameLine();
    if (ImGui::Button("Whole world")) move_camera(editor, 0, Camera{}.y, editor.scene.width / 360.0);
    ui::hint("Scroll to zoom, drag with the right button to move.");
}

void show_camera(Editor& editor, Object& camera) {
    const Object* live = editor.scene.live_camera(editor.frame);
    ImGui::BeginDisabled(live && live->id == camera.id && editor.scene.look_through.camera == 0);
    if (ui::wide_button("Use from the playhead on")) cut_to(editor, camera.id);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("The film switches to this camera here. Adds a key to the Camera row of the timeline");

    if (ImGui::Checkbox("Look through it", &editor.looks_through_selected)) editor.go_to(editor.frame);
    ImGui::SetItemTooltip("The preview shows what this camera sees, and moving the view moves the camera");

    ImGui::SeparatorText("Movement");
    ImGui::PushID("view");
    show_key_button(editor, camera.view);
    ImGui::PopID();
    ImGui::SameLine();
    Camera view = editor.scene.view_of(camera, editor.frame);
    auto zoom = static_cast<float>(view.zoom);
    if (ImGui::DragFloat(ui::field("Zoom"), &zoom, zoom * 0.01f, 1.0f, 5000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp)) {
        editor.go_to(editor.frame);
        Camera changed = Camera::from(camera.view.at(editor.whole_frame()));
        changed.zoom = zoom;
        camera.view.set(editor.whole_frame(), changed.value());
    }
    ui::hint("Look through it, then scroll and drag with the right button. With keys, every move sets a key at the playhead.");

    ImGui::SeparatorText("Follow");
    const auto choose = [&](const char* label, bool paths, int now) {
        int chosen = -1;
        const Object* current = editor.scene.find(now);
        if (ImGui::BeginCombo(ui::field(label), current ? current->name.c_str() : "(nothing)")) {
            if (ImGui::Selectable("(nothing)", !current)) chosen = 0;
            for (const Object& other : editor.scene.objects) {
                if ((other.shape == Shape::path) != paths || !(paths ? editor.scene.can_follow(camera.id, other.id) : editor.scene.can_parent(camera.id, other.id))) continue;
                ImGui::PushID(other.id);
                if (ImGui::Selectable(other.name.c_str(), other.id == now)) chosen = other.id;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        return chosen == now ? -1 : chosen;
    };
    if (const int chosen = choose("Object", false, camera.parent); chosen >= 0) editor.scene.attach(camera, chosen, editor.frame);
    ImGui::SetItemTooltip("Keeps this object in the picture");
    if (const int chosen = choose("Path", true, camera.follows); chosen >= 0) editor.scene.follow(camera, chosen, editor.frame);
    ImGui::SetItemTooltip("Moves along a path, with the speed of its graph.\nTo follow a group, let the group and the camera use the same path");
    if (editor.scene.path_of(camera.follows)) ImGui::DragInt(ui::field("Frames behind"), &camera.follow_delay, 0.25f, -100000, 100000);

    ImGui::SeparatorText("Effects");
    ImGui::TextDisabled("Shake is made for cameras");
    show_effects(editor, camera);
}

void draw_cameras(Editor& editor, ImVec2 corner, float scale) {
    if (!editor.show_guides) return;
    const Object* live = editor.scene.live_camera(editor.frame);
    const SkMatrix matrix = map_matrix(editor.scene, editor.frame);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    for (const Object& object : editor.scene.objects) {
        if (object.shape != Shape::camera || object.id != editor.selected_object || (live && live->id == object.id && !editor.free_view)) continue;
        // What it sees, as a frame on the map.
        const Camera view = editor.scene.view_of(object, editor.frame);
        const double half_width = editor.scene.width / 2.0 / view.zoom, half_height = editor.scene.height / 2.0 / view.zoom;
        const SkPoint low = matrix.mapPoint({static_cast<float>(view.x - half_width), static_cast<float>(view.y - half_height)});
        const SkPoint high = matrix.mapPoint({static_cast<float>(view.x + half_width), static_cast<float>(view.y + half_height)});
        const ImVec2 a(corner.x + low.x() * scale, corner.y + low.y() * scale), b(corner.x + high.x() * scale, corner.y + high.y() * scale);
        const ImU32 color = camera_color(editor, object.id);
        draw.AddRect(a, b, color, 0, 2.0f);
        draw.AddText(ImVec2(a.x + 6, a.y + 4), color, object.name.c_str());
    }
}
