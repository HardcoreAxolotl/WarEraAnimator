#include "editor/editor.hpp"

#include <imgui_internal.h>  // tabs

#include <algorithm>
#include <cmath>

std::int32_t Editor::whole_frame() const { return static_cast<std::int32_t>(std::lround(frame)); }

void Editor::go_to(double new_frame) {
    frame = std::clamp(std::round(new_frame), 0.0, static_cast<double>(scene.length));
    playing = false;
}

void Editor::select(int id) {
    if (id == selected_object) return;
    selected_object = id;
    placing = Placing::none;
    handle = {};
    if (id != 0) map_choice = {};
    forget_selection();
}

void Editor::forget_selection() {
    selected_keys.clear();
    selected_effects.clear();
    selected_captures.clear();
    selected_relations.clear();
    selected_attacks.clear();
    selected_cuts.clear();
    selected_sounds.clear();
    timeline.selected.clear();
    timeline.dragged.clear();
    timeline.before.clear();
    timeline.drag = TimelineDrag::none;
}

void undo(Editor& editor) {
    if (cancel_timeline_drag(editor)) return;  // that is the change that the user sees
    if (editor.history.undo(editor.scene)) editor.forget_selection();
}

void redo(Editor& editor) {
    if (cancel_timeline_drag(editor)) return;
    if (editor.history.redo(editor.scene)) editor.forget_selection();
}

void show_tab(const char* name) {
    const ImGuiWindow* window = ImGui::FindWindowByName(name);
    if (window && window->DockNode && window->DockNode->TabBar) {
        window->DockNode->TabBar->NextSelectedTabId = window->TabId;
    }
}

void update_editor(Editor& editor, float seconds) {
    // Looking through a camera ends when something else is selected.
    const animation::Object* camera = editor.object();
    if (!camera || camera->shape != animation::Shape::camera) editor.looks_through_selected = false;
    editor.scene.look_through.camera = editor.looks_through_selected && !editor.playing ? camera->id : 0;
    // One undo step per finished change, not one per pixel of a drag.
    const bool scrolling = ImGui::GetTime() - editor.last_scroll < 0.6;
    if (!ImGui::IsAnyItemActive() && !ImGui::IsAnyMouseDown() && !scrolling) editor.history.remember(editor.scene);

    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            if (editor.playing) editor.go_to(editor.frame);
            else editor.playing = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) editor.placing = Placing::none;
        for (const bool forward : {false, true}) {
            if (!ImGui::IsKeyPressed(forward ? ImGuiKey_RightArrow : ImGuiKey_LeftArrow) || ImGui::GetIO().KeyAlt) continue;  // Alt: see timeline.cpp
            if (ImGui::GetIO().KeyCtrl) jump_to_key(editor, forward);
            else editor.go_to(editor.whole_frame() + (forward ? 1 : -1) * (ImGui::GetIO().KeyShift ? 10 : 1));
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Home)) editor.go_to(0);
        if (ImGui::IsKeyPressed(ImGuiKey_End)) editor.go_to(editor.scene.length);

        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D)) duplicate_selected(editor);
        if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) editor.controls_open = !editor.controls_open;
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) undo(editor);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) ||
            ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y)) {
            redo(editor);
        }
    }

    if (editor.playing) {
        editor.frame = std::fmod(editor.frame + seconds * editor.scene.frames_per_second, editor.scene.length);
    }
    editor.frame = std::min(editor.frame, static_cast<double>(editor.scene.length));
}
