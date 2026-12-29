#include <imgui.h>

#include <algorithm>
#include <cmath>

#include "editor/editor.hpp"
#include "editor/ui.hpp"

using animation::Ease;
using animation::EaseKind;

namespace {

// The curve goes from the bottom left (start) to the top right (end).
// There is room above and below for curves that overshoot.
void show_curve(Ease& ease) {
    constexpr float lowest = -0.5f;
    constexpr float highest = 1.5f;
    const float side = std::max(120.0f, std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 16));
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const auto to_screen = [&](float x, float y) {
        return ImVec2(corner.x + x * side, corner.y + (highest - y) / (highest - lowest) * side);
    };

    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImU32 grid = ImGui::GetColorU32(ImGuiCol_Border);
    draw.AddRectFilled(corner, ImVec2(corner.x + side, corner.y + side), ImGui::GetColorU32(ImGuiCol_FrameBg), 4);
    draw.AddLine(to_screen(0, 0), to_screen(1, 0), grid);
    draw.AddLine(to_screen(0, 1), to_screen(1, 1), grid);

    constexpr int steps = 100;
    for (int i = 0; i <= steps; ++i) {
        const float x = static_cast<float>(i) / steps;
        draw.PathLineTo(to_screen(x, ease(x)));
    }
    draw.PathStroke(IM_COL32(250, 180, 82, 255), 2.0f);

    if (ease.kind == EaseKind::custom) {
        for (int i = 0; i < 2; ++i) {
            float& x = ease.handles[i * 2];
            float& y = ease.handles[i * 2 + 1];
            const ImVec2 middle = to_screen(x, y);
            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(ImVec2(middle.x - 8, middle.y - 8));
            ImGui::InvisibleButton("handle", ImVec2(16, 16));
            if (ImGui::IsItemActive()) {
                const ImVec2 moved = ImGui::GetIO().MouseDelta;
                x = std::clamp(x + moved.x / side, 0.0f, 1.0f);
                y = std::clamp(y - moved.y / side * (highest - lowest), lowest, highest);
            }
            const bool bright = ImGui::IsItemHovered() || ImGui::IsItemActive();
            draw.AddLine(to_screen(static_cast<float>(i), static_cast<float>(i)), middle, IM_COL32(150, 150, 160, 255));
            draw.AddCircleFilled(middle, bright ? 7.0f : 5.0f, IM_COL32(120, 200, 255, 255));
            ImGui::PopID();
        }
    }
    ImGui::SetCursorScreenPos(corner);
    ImGui::Dummy(ImVec2(side, side));
}

}  // namespace

void show_easing(Editor& editor) {
    ImGui::Begin("Easing");
    std::vector<Ease*> eases;
    for (animation::Key* key : editor.selected_keys) eases.push_back(&key->ease);
    for (animation::Effect* effect : editor.selected_effects) eases.push_back(&effect->ease);
    if (!editor.selected_sounds.empty()) {
        show_sound(editor, *editor.selected_sounds.front());
        show_link(editor, {editor.selected_sounds.front()->id}, "Together with");
        ImGui::End();
        return;
    }
    if (!editor.selected_markers.empty()) {
        show_marker(editor, *editor.selected_markers.front());
        ImGui::End();
        return;
    }
    const auto on_the_map = [&](const auto& selected) {  // these have nothing to ease, but they can wait for something
        if (selected.empty()) return false;
        const animation::Thing thing{selected.front()->id};
        ImGui::TextWrapped("%s", moment_name(editor, {thing}).c_str());
        show_link(editor, thing, "Together with");
        ImGui::End();
        return true;
    };
    if (on_the_map(editor.selected_relations) || on_the_map(editor.selected_attacks) || on_the_map(editor.selected_captures)) return;
    if (!editor.selected_cuts.empty()) {  // where this key of the camera row switches to
        show_cut(editor, *editor.selected_cuts.front());
        show_link(editor, {editor.selected_cuts.front()->id}, "Together with");
        if (editor.selected_cuts.front()->fly == 0 && eases.empty()) {
            ImGui::End();
            return;
        }
        for (animation::CameraCut* cut : editor.selected_cuts) eases.push_back(&cut->ease);
    }

    if (eases.empty()) {
        // Something on a path has no keys to ease: the graph of the path decides.
        const animation::Object* object = editor.object();
        const animation::Group* group = editor.group();
        const int id = object ? (object->shape == animation::Shape::path ? object->id : object->follows) : group ? group->follows : 0;
        if (editor.scene.path_of(id)) {
            animation::Object& path = *editor.scene.find(id);
            ImGui::TextDisabled("Speed along %s", path.name.c_str());
            show_speed_graph(editor, path);
            ImGui::End();
            return;
        }
        ui::hint("Select a key or an effect in the timeline to choose how it moves: steady, soft, bouncing...");
        ImGui::End();
        return;
    }

    // The first one is shown. A change goes to all of them.
    Ease ease = *eases.front();
    int kind = static_cast<int>(ease.kind);
    if (ImGui::Combo(ui::field("Easing"), &kind, animation::ease_names.data(), static_cast<int>(animation::ease_names.size()))) {
        ease.kind = static_cast<EaseKind>(kind);
    }
    show_curve(ease);
    if (ease != *eases.front()) {
        for (Ease* other : eases) *other = ease;
    }

    if (!editor.selected_keys.empty()) {
        float arc = editor.selected_keys.front()->arc;
        if (ImGui::SliderFloat(ui::field("Arc"), &arc, -1.0f, 1.0f)) {
            for (animation::Object& object : editor.scene.objects) {
                for (animation::Track* track : {&object.track(animation::Property::position), &object.view}) {
                    for (animation::Key& key : track->keys) {
                        if (std::ranges::find(editor.selected_keys, &key) != editor.selected_keys.end()) key.arc = arc;
                    }
                }
            }
        }
        ImGui::SetItemTooltip("Bends the way from a position key to the next one");
    }
    ImGui::TextDisabled("%d selected", static_cast<int>(eases.size()));
    ImGui::End();
}
