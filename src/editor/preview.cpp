#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "group_render.hpp"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "map.hpp"
#include "render.hpp"

using animation::Object;
using animation::Property;
using animation::Track;
using animation::Value;

namespace {

std::string region_at(const Editor& editor, SkPoint point) {
    const int index = editor.assets.world->region_at(map_place(editor, point));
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
    } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {  // less is a click, for the menu
        const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Right);
        if (moved.x == 0.0f && moved.y == 0.0f) return;
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Right);
        camera.x -= moved.x / scale / camera.zoom;
        camera.y -= moved.y / scale / camera.zoom;
    } else {
        return;
    }
    if (editor.free_view) editor.free_view = camera;
    else move_camera(editor, camera.x, camera.y, camera.zoom);
}

std::string owner_of(const Editor& editor, const std::string& region) {
    const int index = editor.assets.world->region_index(region);
    return index < 0 ? "" : owner_now(editor, index);
}

// Ctrl+click: more things, more regions, or with Shift whole countries.
void select_more(Editor& editor, SkPoint point, bool has_map) {
    int chosen = object_at(editor.assets.typeface, editor.scene, editor.frame, point);
    if (chosen == 0) chosen = group_at(editor.assets, editor.scene, editor.frame, point);
    if (chosen != 0) {
        editor.toggle(chosen);
    } else if (const std::string region = has_map ? region_at(editor, point) : ""; !region.empty()) {
        editor.select(0);
        const std::string owner = owner_of(editor, region);
        editor.map_choice.toggle({owner, ImGui::GetIO().KeyShift && !owner.empty() ? "" : region});
    }
}

// Everything whose middle is in the box. Regions only if there is nothing else.
void select_box(Editor& editor, const SkRect& box, bool has_map) {
    std::set<int> ids = editor.selection();
    const std::size_t before = ids.size();
    const auto look_at = [&](const auto& thing) {
        if (thing.locked || !thing.exists_at(editor.frame)) return;
        const SkRect place = box_of(editor, thing.id);
        if (!place.isEmpty() && box.contains(place.centerX(), place.centerY())) ids.insert(thing.id);
    };
    for (const Object& object : editor.scene.objects) look_at(object);
    for (const animation::Group& group : editor.scene.groups) look_at(group);
    if (ids.size() > before) {
        editor.select_all({ids.begin(), ids.end()});
        return;
    }
    if (!has_map) return;
    const SkMatrix matrix = map_matrix(editor.scene, editor.frame);
    for (const warera::Region& region : editor.assets.world->regions) {
        const SkPoint middle = matrix.mapPoint(region.label);
        if (!box.contains(middle.x(), middle.y())) continue;
        editor.select(0);
        editor.map_choice.add({owner_of(editor, region.id), region.id});
    }
}

}  // namespace

// The region of the battle whose card from the world is here, or nothing.
std::string card_at(const Editor& editor, SkPoint point) {
    std::string found;
    for (const MapCard& card : map_cards(*editor.assets.world, editor.scene, editor.frame)) {
        if (card.box.contains(point.x(), point.y())) found = editor.assets.world->regions[static_cast<std::size_t>(card.region)].id;
    }
    return found;
}

// It is a part of the preview's picture, and never of the film. The main one is white, and the others are blue. The tint
// shows what is selected also when the camera is so close that no border is in sight.
void draw_map_choice(SkCanvas& canvas, const Editor& editor) {
    if (!editor.assets.world || !editor.scene.map.shown || !editor.map_choice.country) return;
    const warera::World& world = *editor.assets.world;
    const std::vector<MapPick> picks = editor.map_choice.all();
    const int main = static_cast<int>(picks.size()) - 1;
    std::vector<int> inside(world.regions.size(), -1);  // which pick
    for (int i = 0; i <= main; ++i) {
        for (std::size_t region = 0; region < inside.size(); ++region) if (is_picked(editor, picks[static_cast<std::size_t>(i)], static_cast<int>(region))) inside[region] = i;
    }
    const SkMatrix matrix = map_matrix(editor.scene, editor.frame);
    const float scale = matrix.mapVector(1, 0).length(), pixel = static_cast<float>(std::min(editor.scene.width, editor.scene.height)) / 720.0f / std::max(scale, 1e-6f);
    const warera::Level& level = world.level_for(editor.scene.camera_at(editor.frame).zoom);
    canvas.save();
    canvas.concat(matrix);
    SkPaint tint;  // without smooth edges, or there would be lines between the regions
    for (std::size_t region = 0; region < inside.size(); ++region) {
        if (inside[region] < 0 || editor.playing) continue;  // while it plays, the units keep their own colors
        tint.setColor4f(inside[region] == main ? SkColor4f{1, 1, 1, 0.20f} : SkColor4f{0.35f, 0.75f, 1, 0.24f});
        canvas.drawPath(level.paths[region], tint);
    }
    SkPathBuilder bright, blue;
    for (const warera::Border& border : level.borders) {
        const int a = inside[static_cast<std::size_t>(border.a)], b = border.b >= 0 ? inside[static_cast<std::size_t>(border.b)] : -1;
        if (a == b || border.points.empty()) continue;
        SkPathBuilder& line = a == main || b == main ? bright : blue;
        line.moveTo(border.points.front());
        for (const SkPoint& point : border.points) line.lineTo(point);
    }
    const auto draw = [&](const SkPath& path, SkColor4f color) {
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setColor4f({0, 0, 0, 0.75f});  // a dark edge: also seen on snow
        paint.setStrokeWidth(5.5f * pixel);
        canvas.drawPath(path, paint);
        paint.setColor4f(color);
        paint.setStrokeWidth(3 * pixel);
        canvas.drawPath(path, paint);
    };
    draw(blue.detach(), {0.47f, 0.78f, 1, 1});
    draw(bright.detach(), {1, 1, 1, 1});
    canvas.restore();
    if (editor.map_choice.card.empty() || editor.playing) return;
    for (const MapCard& card : map_cards(world, editor.scene, editor.frame)) {
        if (world.regions[static_cast<std::size_t>(card.region)].id != editor.map_choice.card) continue;
        SkPaint frame;
        frame.setAntiAlias(true);
        frame.setStyle(SkPaint::kStroke_Style);
        frame.setColor4f({0.47f, 0.78f, 1, 1});
        frame.setStrokeWidth(2.5f * pixel * scale);
        canvas.drawRoundRect(card.box.makeOutset(3, 3), 8, 8, frame);
    }
}

// The land of an attack that is being planned, in the colors of the new owners and with numbers for the order.
void draw_attack_plan(SkCanvas& canvas, const Editor& editor) {
    const std::vector<animation::PlannedCapture>& plan = editor.attack_window.plan;
    if (plan.empty() || !editor.attack_window.open || !editor.assets.world || !editor.scene.map.shown) return;
    const warera::World& world = *editor.assets.world;
    const SkMatrix matrix = map_matrix(editor.scene, editor.frame);
    const warera::Level& level = world.level_for(editor.scene.camera_at(editor.frame).zoom);
    const float pixel = static_cast<float>(std::min(editor.scene.width, editor.scene.height)) / 720.0f;
    canvas.save();
    canvas.concat(matrix);
    SkPaint paint;
    for (const animation::PlannedCapture& one : plan) {
        if (one.back || static_cast<std::size_t>(one.region) >= world.regions.size()) continue;
        SkColor4f color = country_unit_color(world, editor.scene.map, one.owner);
        color.fA = 0.7f;
        paint.setColor4f(color);
        canvas.drawPath(level.paths[static_cast<std::size_t>(one.region)], paint);
    }
    canvas.restore();
    SkFont font(editor.assets.typeface, 15 * pixel);
    paint.setAntiAlias(true);
    int number = 0;
    for (const animation::PlannedCapture& one : plan) {
        if (one.back || static_cast<std::size_t>(one.region) >= world.regions.size()) continue;
        const SkPoint place = matrix.mapPoint(world.regions[static_cast<std::size_t>(one.region)].label);
        const std::string text = std::to_string(++number);
        paint.setColor4f({0, 0, 0, 0.75f});
        canvas.drawCircle(place, 13 * pixel, paint);
        paint.setColor4f({1, 1, 1, 1});
        const float width = font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
        canvas.drawString(text.c_str(), place.x() - width / 2, place.y() + 5.4f * pixel, font, paint);
    }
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

static bool is_locked(Editor& editor) {
    const Object* object = editor.object();
    const animation::Group* group = editor.group();
    return object ? object->locked : group && group->locked;
}

void show_preview(Editor& editor, ImTextureID picture) {
    ImGui::Begin("Preview");
    ImGui::Checkbox("Guides", &editor.show_guides);
    ImGui::SetItemTooltip("The box around the selected object and the path of its keys");

    if (const Object* camera = editor.object(); camera && camera->shape == animation::Shape::camera) {
        ImGui::SameLine();
        if (ImGui::Checkbox(("Look through " + camera->name).c_str(), &editor.looks_through_selected)) editor.go_to(editor.frame);
        ImGui::SetItemTooltip("Otherwise you see the film, with the camera it uses at this frame");
    } else if (editor.free_view) {
        ImGui::SameLine(0, 20);
        if (ImGui::Button("Back to the film's camera")) editor.free_view.reset();
        ImGui::SetItemTooltip("You are looking around. The film does not change");
        ImGui::SameLine();
        if (ImGui::Button("Move the camera here")) {
            const animation::Camera here = *editor.free_view;
            editor.free_view.reset();
            editor.scene.look_through = {};
            move_camera(editor, here.x, here.y, here.zoom);
        }
        ImGui::SetItemTooltip("The film's camera looks from here at this frame");
    } else if (const Object* live = editor.scene.live_camera(editor.frame)) {
        ImGui::SameLine(0, 20);
        ImGui::TextDisabled("Camera: %s", live->name.c_str());
    }
    if (editor.world_window.paint) {  // a click does not select anything then, so it has to be seen from here
        ImGui::SameLine(0, 20);
        ImGui::TextColored(ui::warning, "Painting land");
        ImGui::SameLine();
        if (ImGui::Button("Stop")) editor.world_window.paint = false;
        ImGui::SetItemTooltip("Then a click selects countries again (Escape)");
    }
    ImGui::SameLine();
    ui::help("Click: select. Drag: move. Right-click: everything you can do with it.\nScroll: zoom the camera. Drag with the right button: move the camera.\nClick a country once for all of it, and again, or double-click, for one region.\nCtrl+click selects more, and Ctrl+drag draws a box.");
    if (editor.settings.show_meter) {
        ImGui::SameLine(0, 20);
        ImGui::TextDisabled("%.1f ms a picture", editor.picture_time);
    }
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

    editor.mouse = ImGui::IsItemHovered() ? std::optional(point) : std::nullopt;
    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < std::pow(ImGui::GetIO().MouseDragThreshold, 2.0f)) {
        open_right_click(editor, point);
    }

    // First the things of the selected group, which lie on top of everything.
    const bool clicked = ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool placed = clicked && place_click(editor, point);
    const bool busy = placed || (!painting && !is_locked(editor) && (drag_handles(editor, corner, scale) || drag_path(editor, corner, scale)));
    if (placed) editor.go_to(editor.frame);
    if (clicked && !busy && !painting && ImGui::GetIO().KeyCtrl) {
        editor.go_to(editor.frame);
        editor.box_from = point;  // a click or a box: see when the button is up again
    } else if (clicked && !busy) {
        editor.go_to(editor.frame);
        int chosen = painting ? 0 : object_at(editor.assets.typeface, editor.scene, editor.frame, point);
        if (chosen == 0 && !painting) chosen = group_at(editor.assets, editor.scene, editor.frame, point);
        editor.select_after = chosen != 0 && editor.selection().size() > 1 && editor.selection().contains(chosen) ? chosen : 0;
        if (editor.select_after == 0) editor.select(chosen);
        if (has_map && !painting && chosen == 0) {
            const bool twice = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            if (const std::string card = card_at(editor, point); card.empty()) {
                const std::string region = region_at(editor, point);
                editor.map_choice.click(region, owner_of(editor, region), twice);
            } else if (!twice || !own_card(editor, card)) {
                editor.map_choice = {owner_of(editor, card), card, {}, card};
            }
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
    if (editor.box_from) {
        const ImVec2 far = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
        const bool is_box = far.x != 0 || far.y != 0;
        SkRect box = SkRect::MakeLTRB(editor.box_from->x(), editor.box_from->y(), point.x(), point.y());
        box.sort();
        if (is_box) {
            const ImVec2 a(corner.x + box.left() * scale, corner.y + box.top() * scale), b(corner.x + box.right() * scale, corner.y + box.bottom() * scale);
            ImGui::GetWindowDrawList()->AddRectFilled(a, b, IM_COL32(120, 200, 255, 40));
            ImGui::GetWindowDrawList()->AddRect(a, b, IM_COL32(120, 200, 255, 255));
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (is_box) select_box(editor, box, has_map);
            else select_more(editor, *editor.box_from, has_map);
            editor.box_from.reset();
            show_tab("Inspector");
        }
        object = editor.object();
    } else if (!painting && !busy && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        // The threshold of IsMouseDragging keeps a plain click from nudging the object or adding a key.
        const ImVec2 total = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
        std::set<int> moved = editor.selection();
        std::erase_if(moved, [&](int id) {
            const Object* one = editor.scene.find(id);
            return one ? one->locked : editor.scene.find_group(id)->locked;
        });
        move_things(editor, moved, {total.x / scale, total.y / scale}, false);
        editor.select_after = 0;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (const int only = std::exchange(editor.select_after, 0); only != 0) editor.select(only);
        object = editor.object();
    }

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
    draw_bad_places(editor, corner, scale);
    for (const int id : editor.others) {
        const SkRect box = editor.show_guides ? box_of(editor, id) : SkRect::MakeEmpty();
        if (!box.isEmpty()) ImGui::GetWindowDrawList()->AddRect(ImVec2(corner.x + box.left() * scale, corner.y + box.top() * scale), ImVec2(corner.x + box.right() * scale, corner.y + box.bottom() * scale), IM_COL32(120, 200, 255, 200), 0, 1.5f);
    }
    ImGui::GetWindowDrawList()->PopClipRect();
    show_right_click(editor);
    show_missing_map(editor, corner, size);
    ImGui::End();
}
