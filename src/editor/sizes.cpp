// How big new things are. Everybody likes other sizes, so these belong to the user and not to a film.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "units.hpp"

using animation::Group;
using animation::Object;
using animation::Shape;

namespace {

struct Kind {
    std::string name;
    float on_map = 0, on_screen = 0;  // the usual size: map units, and units of the UI
};

// All kinds of things that have a size of their own.
const std::vector<Kind>& all_kinds() {
    static const std::vector<Kind> kinds = [] {
        const Object plain;
        const float step = units::board_scale;
        std::vector<Kind> made;
        for (const units::UnitInfo& unit : units::all) made.push_back({std::string(unit.name), unit.map_size * step, unit.size});
        made.push_back({"Battle card", 400 * step, 460});
        made.push_back({"Military unit", 190 * step, 200});
        made.push_back({"Player", 90 * step, plain.width * 0.45f});
        made.push_back({"Text", 100 * step, plain.height});
        made.push_back({"Image", 200 * step, plain.width});
        made.push_back({"Shape", 200 * step, plain.width});
        made.push_back({"Path line", 5 * step, 5});
        return made;
    }();
    return kinds;
}

std::string kind_of(const Object& object) {
    switch (object.shape) {
        case Shape::unit: return object.unit;
        case Shape::battle: return "Battle card";
        case Shape::player: return "Player";
        case Shape::base: return "Military unit";
        case Shape::text: return "Text";
        case Shape::image: return "Image";
        case Shape::path: return "Path line";
        case Shape::camera: return "";
        default: return "Shape";
    }
}

// The number that says how big it is.
float size_of(const Object& object) { return object.shape == Shape::path ? object.outline : object.shape == Shape::text ? object.height : object.width; }

float usual_size(const Editor& editor, const std::string& kind, bool on_map) {
    const auto found = std::ranges::find(all_kinds(), kind, &Kind::name);
    if (found == all_kinds().end()) return 0;
    const auto& changed = on_map ? editor.settings.map_sizes : editor.settings.screen_sizes;
    const auto factor = changed.find(kind);
    return (on_map ? found->on_map : found->on_screen) * (factor == changed.end() ? 1.0f : factor->second);
}

void set_factor(std::map<std::string, float>& sizes, const std::string& kind, float factor) {
    factor = std::clamp(factor, smallest_size, biggest_size);
    if (std::abs(factor - 1) < 0.005f) sizes.erase(kind);
    else sizes[kind] = factor;
}

void set_usual_size(Editor& editor, const std::string& kind, bool on_map, float size) {
    const auto found = std::ranges::find(all_kinds(), kind, &Kind::name);
    if (found != all_kinds().end()) set_factor(on_map ? editor.settings.map_sizes : editor.settings.screen_sizes, kind, size / (on_map ? found->on_map : found->on_screen));
}

// Two buttons, only if this one is not as big as new ones are. True: it should get the usual size.
bool show_difference(Editor& editor, const std::string& kind, bool on_map, float size) {
    const float usual = usual_size(editor, kind, on_map);
    if (usual <= 0 || std::abs(size / usual - 1) < 0.01f) return false;
    if (ImGui::SmallButton("Make new ones this big")) {
        set_usual_size(editor, kind, on_map, size);
        editor.message = "New ones are this big from now on. All sizes are in Settings, Sizes";
    }
    ImGui::SetItemTooltip("%s: %d%% of the size that comes with the editor", kind.c_str(), static_cast<int>(std::lround(100 * size / (usual_size(editor, kind, on_map) / [&] {
        const auto& changed = on_map ? editor.settings.map_sizes : editor.settings.screen_sizes;
        const auto found = changed.find(kind);
        return found == changed.end() ? 1.0f : found->second;
    }()))));
    ImGui::SameLine();
    const bool back = ImGui::SmallButton("Usual size");
    ImGui::SetItemTooltip("Makes this one as big as new ones are");
    return back;
}

void resize_film(Editor& editor) {
    for (Object& object : editor.scene.objects) set_usual_size(editor, object);
    for (Group& group : editor.scene.groups) set_usual_size(editor, group);
    for (const Object& object : editor.scene.objects) if (object.shape == Shape::unit) keep_on_ground(editor, object.id, true);
    for (const Group& group : editor.scene.groups) keep_on_ground(editor, group.id, true);
    editor.message = "Everything in this film has your sizes now. Undo puts it back";
}

}  // namespace

void set_usual_size(const Editor& editor, Object& object) {
    const float wanted = usual_size(editor, kind_of(object), editor.scene.on_board(object)), now = size_of(object);
    if (wanted <= 0) return;
    if (object.shape == Shape::path || now <= 0) {
        (object.shape == Shape::path ? object.outline : object.shape == Shape::text ? object.height : object.width) = wanted;
        return;
    }
    const float factor = wanted / now;  // it keeps its shape
    for (float* length : {&object.width, &object.height, &object.outline, &object.corner}) *length *= factor;
}

void set_usual_size(const Editor& editor, Group& group) {
    if (const float wanted = usual_size(editor, group.unit, true); wanted > 0) group.length = wanted;
}

void show_usual_size(Editor& editor, Object& object) {
    ImGui::PushID("usual");
    if (show_difference(editor, kind_of(object), editor.scene.on_board(object), size_of(object))) set_usual_size(editor, object);
    ImGui::PopID();
}

void show_usual_size(Editor& editor, Group& group) {
    ImGui::PushID("usual");
    if (show_difference(editor, group.unit, true, group.length)) set_usual_size(editor, group);
    ImGui::PopID();
}

void show_size_settings(Editor& editor) {
    Settings& settings = editor.settings;
    ui::hint("How big new things are. 100% is the size that comes with the editor. Drag a number, or double-click to type one.");
    const auto change_all = [&](float factor) {
        for (const Kind& kind : all_kinds()) {
            for (auto* sizes : {&settings.map_sizes, &settings.screen_sizes}) {
                const auto found = sizes->find(kind.name);
                set_factor(*sizes, kind.name, (found == sizes->end() ? 1.0f : found->second) * factor);
            }
        }
    };
    if (ImGui::Button("All smaller")) change_all(1 / 1.1f);
    ImGui::SameLine();
    if (ImGui::Button("All bigger")) change_all(1.1f);
    ImGui::SameLine();
    ImGui::BeginDisabled(settings.map_sizes.empty() && settings.screen_sizes.empty());
    if (ImGui::Button("All back to 100%")) {
        settings.map_sizes.clear();
        settings.screen_sizes.clear();
    }
    ImGui::EndDisabled();
    if (ImGui::BeginTable("sizes", 3, ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("");
        ImGui::TableSetupColumn("On the map");
        ImGui::TableSetupColumn("On the screen");
        ImGui::TableHeadersRow();
        for (const Kind& kind : all_kinds()) {
            ImGui::PushID(kind.name.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(kind.name.c_str());
            for (auto* sizes : {&settings.map_sizes, &settings.screen_sizes}) {
                ImGui::TableNextColumn();
                const auto found = sizes->find(kind.name);
                float percent = 100 * (found == sizes->end() ? 1.0f : found->second);
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::DragFloat(sizes == &settings.map_sizes ? "##map" : "##screen", &percent, 0.5f, 100 * smallest_size, 100 * biggest_size, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) set_factor(*sizes, kind.name, percent / 100);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ui::wide_button("Use these sizes for everything in this film")) resize_film(editor);
    ui::hint("Without this button, things that are already in a film stay as they are.");
}
