#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>  // bars at the edges of the window

#include <algorithm>
#include <cmath>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include "animation/project.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"

namespace {

// Every question opens the system's own file window. Its answer may come from another thread,
// so it only leaves the path in a mailbox, and show_menu() picks it up.
struct Question {
    std::shared_ptr<FileAnswer> answer;
    FileAction action;
};

void SDLCALL take_answer(void* data, const char* const* files, int) {
    const std::unique_ptr<Question> question(static_cast<Question*>(data));
    const std::scoped_lock lock(question->answer->mutex);
    if (!files) question->answer->error = SDL_GetError();
    else if (files[0]) {
        question->answer->path = files[0];
        question->answer->action = question->action;
    }
}

void ask_file(Editor& editor, FileAction action) {
    static constexpr SDL_DialogFileFilter project[]{{"War Era Animator project", "json"}};
    static constexpr SDL_DialogFileFilter video[]{{"MP4 video", "mp4"}};
    static constexpr SDL_DialogFileFilter sound[]{{"Sound", "mp3;wav;ogg;opus;flac;m4a;aac"}, {"Video, for its sound", "mp4;mkv;webm;mov"}};
    static constexpr SDL_DialogFileFilter image[]{{"Picture", "png;jpg;jpeg;webp"}};
    auto* question = new Question{editor.file_answer, action};
    SDL_Window* window = SDL_GetKeyboardFocus();
    if (action == FileAction::open) SDL_ShowOpenFileDialog(take_answer, question, window, project, 1, nullptr, false);
    else if (action == FileAction::image) SDL_ShowOpenFileDialog(take_answer, question, window, image, 1, nullptr, false);
    else if (action == FileAction::sound) SDL_ShowOpenFileDialog(take_answer, question, window, sound, 2, nullptr, false);
    else if (action == FileAction::save) SDL_ShowSaveFileDialog(take_answer, question, window, project, 1, nullptr);
    else SDL_ShowSaveFileDialog(take_answer, question, window, video, 1, nullptr);
}

void use_answer(Editor& editor) {
    std::filesystem::path path;
    FileAction action{};
    {
        const std::scoped_lock lock(editor.file_answer->mutex);
        if (!editor.file_answer->error.empty()) editor.message = std::exchange(editor.file_answer->error, "");
        path = std::exchange(editor.file_answer->path, {});
        action = editor.file_answer->action;
    }
    if (path.empty()) return;
    if (action == FileAction::open) {
        open_project(editor, path);
    } else if (action == FileAction::save) {
        if (path.extension() != ".json") path += ".json";
        save_project_as(editor, path);
    } else if (action == FileAction::image) {
        if (animation::Object* object = editor.scene.find(editor.image_for)) set_image(editor, *object, path);
        else add_image(editor, path);
    } else if (action == FileAction::sound) {
        add_sound(editor, path);
    } else if (!sounds_ready(editor)) {
        editor.message = "Not exported: the sounds are still being loaded. Try again in a moment.";
    } else if (!pictures_ready(editor)) {
        editor.message = "Not exported: the pictures of the players are still being loaded. Try again in a moment.";
    } else {
        if (path.extension() != ".mp4") path += ".mp4";
        editor.exporter.start(editor.scene, editor.assets, path);
    }
}

void save(Editor& editor) {
    if (editor.project_file.empty()) ask_file(editor, FileAction::save);
    else save_project_as(editor, editor.project_file);
}

void show_quit_question(Editor& editor) {
    if (editor.asks_to_quit) {
        editor.asks_to_quit = false;
        if (editor.scene == editor.saved_scene) editor.quit = true;
        else ImGui::OpenPopup("Quit?");
    }
    if (ImGui::BeginPopupModal("Quit?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The project has changes that are not saved.");
        ImGui::Spacing();
        if (ImGui::Button("Quit without saving")) editor.quit = true;
        ImGui::SameLine();
        if (ui::main_button("Keep working")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

constexpr ImGuiWindowFlags bar_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                                       ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoMove;

// Everything after this is at the right side of the bar.
void to_the_right(float width) {
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - width));
}

}  // namespace

void show_film(Editor& editor) {
    animation::Scene& scene = editor.scene;
    struct Size { const char* name; int width, height; };
    constexpr Size sizes[]{{"Wide, 1280 x 720", 1280, 720},
                           {"Wide, 1920 x 1080", 1920, 1080},
                           {"Phone, 1080 x 1920", 1080, 1920},
                           {"Square, 1080 x 1080", 1080, 1080}};
    const std::string now = std::to_string(scene.width) + " x " + std::to_string(scene.height);
    if (ImGui::BeginCombo(ui::field("Size"), now.c_str())) {
        for (const Size& size : sizes) {
            if (ImGui::Selectable(size.name, scene.width == size.width && scene.height == size.height)) scene.resize(size.width, size.height);
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginCombo(ui::field("Speed"), (std::to_string(std::lround(scene.frames_per_second)) + " frames per second").c_str())) {
        for (const double rate : {24.0, 30.0, 60.0}) {
            const std::string name = std::to_string(static_cast<int>(rate)) + " frames per second";
            if (ImGui::Selectable(name.c_str(), scene.frames_per_second == rate)) scene.frames_per_second = rate;
        }
        ImGui::EndCombo();
    }
    ImGui::ColorEdit3(ui::field("Background"), scene.background.data());
    ImGui::SliderFloat(ui::field("Shaking"), &scene.shake, 0.0f, 2.0f, scene.shake <= 0 ? "off" : "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("How much the board shakes when something explodes. The UI layer stays still");
}

void ask_image(Editor& editor, int object) {
    editor.image_for = object;
    ask_file(editor, FileAction::image);
}

void ask_sound(Editor& editor) { ask_file(editor, FileAction::sound); }

void open_project(Editor& editor, const std::filesystem::path& file) {
    try {
        editor.scene = animation::load_project(file);
        editor.world_window.wants_map = false;  // the project says which map it has, if any
        editor.saved_scene = editor.scene;
        editor.project_file = file;
        editor.pictures.errors.clear();
        editor.sounds.errors.clear();
        editor.select(0);
        editor.map_choice = {};
        editor.forget_selection();
        editor.go_to(0);
        editor.message = "Opened " + file.string();
    } catch (const std::exception& error) {  // the old project is still open
        editor.message = "Not opened: " + std::string(error.what());
    }
}

void save_project_as(Editor& editor, const std::filesystem::path& file) {
    try {
        animation::save_project(editor.scene, file);
        editor.saved_scene = editor.scene;
        editor.project_file = file;
        editor.message = "Saved " + file.string();
    } catch (const std::exception& error) {
        editor.message = "Not saved: " + std::string(error.what());
    }
}

void show_menu(Editor& editor) {
    use_answer(editor);

    bool open_file = ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_O);
    bool save_file = ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S);
    bool save_new_file = ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S);

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Project")) {
            if (ImGui::MenuItem("New")) {  // Ctrl+Z brings the old one back
                editor.scene = {};
                editor.world_window.wants_map = true;
                editor.project_file.clear();
                editor.select(0);
                editor.forget_selection();
                editor.go_to(0);
            }
            open_file |= ImGui::MenuItem("Open...", "Ctrl+O");
            save_file |= ImGui::MenuItem("Save", "Ctrl+S");
            save_new_file |= ImGui::MenuItem("Save as...", "Ctrl+Shift+S");
            ImGui::Separator();
            if (ImGui::MenuItem("Export MP4...", nullptr, false, !editor.exporter.running())) {
                ask_file(editor, FileAction::export_video);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            const bool chosen = editor.object() || editor.group();
            if (ImGui::MenuItem("Undo", "Ctrl+Z")) undo(editor);
            if (ImGui::MenuItem("Redo", "Ctrl+Shift+Z")) redo(editor);
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, chosen)) duplicate_selected(editor);
            if (ImGui::MenuItem("Delete", "Del", false, chosen)) remove_selected(editor);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Film")) {
            ImGui::Dummy({ImGui::GetFontSize() * 20, 0});
            show_film(editor);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View")) {
            if (ImGui::MenuItem("Bigger text", nullptr, false, ui::size() < 2.0f)) ui::set_size(ui::size() + 0.1f);
            if (ImGui::MenuItem("Smaller text", nullptr, false, ui::size() > 0.8f)) ui::set_size(ui::size() - 0.1f);
            if (ImGui::MenuItem("Normal text")) ui::set_size(1.0f);
            ImGui::Separator();
            if (ImGui::MenuItem("Put all windows back")) ui::reset_layout();
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Settings")) editor.settings_open = true;
        if (ImGui::MenuItem("Help")) editor.controls_open = true;
        ImGui::EndMainMenuBar();
    }

    if (open_file) ask_file(editor, FileAction::open);
    if (save_file) save(editor);
    if (save_new_file) ask_file(editor, FileAction::save);
    show_quit_question(editor);
}

void show_toolbar(Editor& editor) {
    const float height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 1.2f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, ImGui::GetStyle().WindowPadding.y * 0.6f));
    if (ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, height, bar_flags)) {
        const float gap = ImGui::GetFontSize() * 1.5f;
        show_add_button(editor, {ImGui::GetFontSize() * 6, 0});
        ImGui::SetItemTooltip("Units, battles, text, pictures, sounds, players, paths and cameras");
        ImGui::SameLine(0, gap);
        if (ImGui::Button("Undo")) undo(editor);
        ImGui::SetItemTooltip("Ctrl+Z");
        ImGui::SameLine();
        if (ImGui::Button("Redo")) redo(editor);
        ImGui::SetItemTooltip("Ctrl+Shift+Z");
        ImGui::SameLine(0, gap);
        if (ImGui::Button("Save")) save(editor);
        ImGui::SetItemTooltip("Ctrl+S");
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        const std::string name = editor.project_file.empty() ? "New project" : editor.project_file.stem().string();
        ImGui::TextDisabled("%s%s", name.c_str(), editor.scene != editor.saved_scene ? "  (not saved)" : "");

        if (editor.exporter.running()) {
            to_the_right(ImGui::GetFontSize() * 17);
            ImGui::ProgressBar(editor.exporter.done(), ImVec2(ImGui::GetFontSize() * 12, 0));
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) editor.exporter.cancel();
            editor.export_message_shown = false;
        } else {
            if (!editor.export_message_shown) editor.message = editor.exporter.message();
            editor.export_message_shown = true;
            to_the_right(ImGui::GetFontSize() * 8);
            if (ImGui::Button("Export film...", {-FLT_MIN, 0})) ask_file(editor, FileAction::export_video);
            ImGui::SetItemTooltip("Makes an MP4 video");
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void show_status(Editor& editor) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, ImGui::GetStyle().FramePadding.y));
    const float height = ImGui::GetTextLineHeight() + ImGui::GetStyle().FramePadding.y * 2;
    if (ImGui::BeginViewportSideBar("##status", ImGui::GetMainViewport(), ImGuiDir_Down, height, bar_flags)) {
        ImGui::TextUnformatted(editor.message.empty() ? "Ready" : editor.message.c_str());
        const std::string film = std::to_string(editor.scene.width) + " x " + std::to_string(editor.scene.height) + ",  " +
                                 std::to_string(std::lround(editor.scene.frames_per_second)) + " frames per second,  F1 for help";
        to_the_right(ImGui::CalcTextSize(film.c_str()).x);
        ImGui::TextDisabled("%s", film.c_str());
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void show_controls(Editor& editor) {
    if (!editor.controls_open) return;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 36, 0), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("Help", &editor.controls_open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        const auto table = [](const char* title, std::initializer_list<std::pair<const char*, const char*>> lines) {
            ImGui::SeparatorText(title);
            if (!ImGui::BeginTable(title, 2, ImGuiTableFlags_RowBg)) return;
            ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 14);
            ImGui::TableSetupColumn("does", ImGuiTableColumnFlags_WidthStretch);
            for (const auto& [what, does] : lines) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(what);
                ImGui::TableNextColumn();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextDisabled("%s", does);
                ImGui::PopTextWrapPos();
            }
            ImGui::EndTable();
        };
        table("In the preview", {{"Click", "Select a thing, or a whole country"},
                                 {"Click again, or double-click", "Select one region of the country"},
                                 {"Drag", "Move the selected thing"},
                                 {"Scroll", "Zoom the camera"},
                                 {"Drag with the right button", "Move the camera"},
                                 {"Double-click a path", "Add a point. Ctrl+click removes one"}});
        table("Keys", {{"Space", "Play or pause"},
                       {"Left, Right", "One frame back or further. With Shift, ten"},
                       {"Ctrl+Left, Ctrl+Right", "To the key before or after this frame"},
                       {"Home, End", "To the start or the end"},
                       {"Ctrl+Z, Ctrl+Shift+Z", "Undo, redo"},
                       {"Ctrl+D", "Duplicate what is selected"},
                       {"Delete", "Remove what is selected. In the timeline: the selected keys"},
                       {"Escape", "Stop placing things"},
                       {"Ctrl+S, Ctrl+O", "Save, open"}});
        table("In the timeline", {{"Drag a key or a bar", "Moves it. It jumps to other keys and to the red line; hold Alt to stop that"},
                                  {"Escape while dragging", "Puts it back"},
                                  {"Shift+click, Ctrl+click", "Select more keys, or draw a box around them"},
                                  {"Double-click a row", "Add a key there"},
                                  {"Ctrl+C, Ctrl+V", "Copy keys, and put them at the red line"},
                                  {"Alt+Left, Alt+Right", "Move the selected keys by one frame"},
                                  {"Ctrl+scroll", "Zoom. Drag with the middle button, or Shift+scroll, to move"},
                                  {"F", "Show the whole film"}});
        table("How to animate", {{"1. Add", "Put something on the board or on the screen"},
                                 {"2. Go to a frame", "Drag the red line in the timeline"},
                                 {"3. Click a diamond", "In the Inspector: it adds a key"},
                                 {"4. Go on and move it", "The next key is made by itself"}});
    }
    ImGui::End();
}
