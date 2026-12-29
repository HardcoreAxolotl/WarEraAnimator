#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>  // bars at the edges of the window

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "animation/project.hpp"
#include "editor/commands.hpp"
#include "editor/editor.hpp"
#include "editor/hotkeys.hpp"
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
        const animation::Scene& film = editor.scene;
        editor.exporter.start(editor.settings.view_in_film ? animation::leave_out(film, editor.settings.view) : film, editor.assets, path);
    }
}

void open_lost_project(Editor& editor) {
    const Autosave::Lost lost = editor.autosave.lost.front();
    const std::vector<std::string> recent = editor.settings.recent;
    open_project(editor, lost.file);
    editor.settings.recent = recent;  // not the file of the autosave
    if (editor.project_file != lost.file) {  // it could not be read
        editor.autosave.lost.erase(editor.autosave.lost.begin());
        return;
    }
    editor.autosave.take(0);
    editor.project_file = lost.project;
    editor.saved_scene = {};  // it still has to be saved
    try {
        if (!lost.project.empty()) editor.saved_scene = animation::load_project(lost.project);
    } catch (const std::exception&) {  // it is gone, and then this is all there is
    }
    editor.message = "This is what was not saved. Save it to keep it";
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

// Opening another project forgets the changes of this one, also for undo.
void show_open_question(Editor& editor) {
    if (!editor.wants_to_open.empty()) ImGui::OpenPopup("Open another project?");
    if (!ImGui::BeginPopupModal("Open another project?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("The project has changes that are not saved.");
    ImGui::Spacing();
    const bool open = ImGui::Button("Open without saving");
    ImGui::SameLine();
    const bool stay = ui::main_button("Keep working");
    if (open) open_project(editor, editor.wants_to_open);
    if (open || stay) {
        editor.wants_to_open.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Projects of an editor that was killed or crashed.
void show_lost_projects(Editor& editor) {
    if (editor.autosave.lost.empty()) return;
    ImGui::OpenPopup("Open what was not saved?");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Open what was not saved?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Autosave::Lost& lost = editor.autosave.lost.front();
    const std::string name = lost.project.empty() ? "a project without a name" : lost.project.filename().string();
    const auto age = std::chrono::duration_cast<std::chrono::minutes>(std::filesystem::file_time_type::clock::now() - lost.time).count();
    ImGui::TextUnformatted("The editor was closed before everything was saved.");
    ImGui::Text("This is %s, from %s ago.", name.c_str(),
                (age < 120 ? std::to_string(age) + " minutes" : age < 48 * 60 ? std::to_string(age / 60) + " hours" : std::to_string(age / 60 / 24) + " days").c_str());
    ImGui::Spacing();
    if (ui::main_button("Open it")) {
        open_lost_project(editor);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Throw it away")) {
        editor.autosave.remove(0);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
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

void ask_image(Editor& editor, int object, int member) {
    editor.image_for = object;
    editor.image_for_member = member;
    ask_file(editor, FileAction::image);
}

void ask_sound(Editor& editor) { ask_file(editor, FileAction::sound); }

void ask_open(Editor& editor) { ask_file(editor, FileAction::open); }
void ask_save_as(Editor& editor) { ask_file(editor, FileAction::save); }
void ask_export(Editor& editor) { ask_file(editor, FileAction::export_video); }

void save_project(Editor& editor) {
    if (editor.project_file.empty()) ask_save_as(editor);
    else save_project_as(editor, editor.project_file);
}

void new_project(Editor& editor) {  // Ctrl+Z brings the old one back
    editor.scene = {};
    editor.settled = editor.scene;
    editor.rules.old_film = false;
    editor.world_window.wants_map = true;
    editor.project_file.clear();
    editor.free_view.reset();
    editor.select(0);
    editor.forget_selection();
    editor.go_to(0);
}

void open_project(Editor& editor, const std::filesystem::path& file) {
    try {
        editor.scene = animation::load_project(file, &editor.rules.old_film);
        editor.rules.moved.clear();
        editor.world_window.wants_map = false;  // the project says which map it has, if any
        editor.saved_scene = editor.settled = editor.scene;
        editor.project_file = file;
        editor.pictures.errors.clear();
        editor.sounds.errors.clear();
        editor.select(0);
        editor.map_choice = {};
        editor.free_view.reset();
        editor.settings.opened(std::filesystem::absolute(file).string());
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
        editor.settings.opened(std::filesystem::absolute(file).string());
        editor.message = "Saved " + file.string();
    } catch (const std::exception& error) {
        editor.message = "Not saved: " + std::string(error.what());
    }
}

void show_menu(Editor& editor) {
    use_answer(editor);

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Project")) {
            command_item(editor, "new");
            command_item(editor, "open");
            if (ImGui::BeginMenu("Open recent", !editor.settings.recent.empty())) {
                std::string chosen;
                for (const std::string& file : editor.settings.recent) {
                    ImGui::PushID(file.c_str());
                    if (ImGui::MenuItem(std::filesystem::path(file).stem().string().c_str())) chosen = file;
                    ImGui::SetItemTooltip("%s", file.c_str());
                    ImGui::PopID();
                }
                if (!chosen.empty()) {
                    if (editor.scene == editor.saved_scene) open_project(editor, chosen);
                    else editor.wants_to_open = chosen;
                }
                ImGui::EndMenu();
            }
            command_item(editor, "save");
            command_item(editor, "save_as");
            ImGui::Separator();
            command_item(editor, "export");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            command_item(editor, "undo");
            command_item(editor, "redo");
            ImGui::Separator();
            for (const char* id : {"cut", "copy", "paste", "duplicate", "delete"}) command_item(editor, id);
            ImGui::Separator();
            for (const char* id : {"select_all", "select_none", "hide", "lock"}) command_item(editor, id);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Film")) {
            for (const char* id : {"marker", "time"}) command_item(editor, id);
            ImGui::Separator();
            ImGui::Dummy({ImGui::GetFontSize() * 20, 0});
            show_film(editor);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View")) {
            for (const char* id : {"focus", "world_view", "film_view", "guides"}) command_item(editor, id);
            ImGui::Separator();
            if (ImGui::MenuItem("Bigger text", nullptr, false, ui::size() < 2.0f)) ui::set_size(ui::size() + 0.1f);
            if (ImGui::MenuItem("Smaller text", nullptr, false, ui::size() > 0.8f)) ui::set_size(ui::size() - 0.1f);
            if (ImGui::MenuItem("Normal text")) ui::set_size(1.0f);
            ImGui::Separator();
            if (ImGui::MenuItem("Put all windows back")) ui::reset_layout();
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Settings")) editor.settings_open = true;
        if (ImGui::MenuItem("Help")) editor.controls_open = true;
        if (ImGui::MenuItem("Report an issue")) start_report(editor);
        ImGui::EndMainMenuBar();
    }

    show_search(editor);
    show_open_question(editor);
    show_lost_projects(editor);
    show_quit_question(editor);
}

void show_toolbar(Editor& editor) {
    const float height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 1.2f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, ImGui::GetStyle().WindowPadding.y * 0.6f));
    if (ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, height, bar_flags)) {
        const float gap = ImGui::GetFontSize() * 1.5f;
        const auto show_key = [&](const char* id) { ImGui::SetItemTooltip("%s", key_text(key_of(editor, command(id))).c_str()); };
        show_add_button(editor, {ImGui::GetFontSize() * 6, 0});
        ImGui::SetItemTooltip("Units, battles, text, pictures, sounds, players, paths and cameras");
        ImGui::SameLine(0, gap);
        if (ImGui::Button("Undo")) undo(editor);
        show_key("undo");
        ImGui::SameLine();
        if (ImGui::Button("Redo")) redo(editor);
        show_key("redo");
        ImGui::SameLine(0, gap);
        if (ImGui::Button("Save")) save_project(editor);
        show_key("save");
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
        if (!editor.rules.problems.empty()) {
            show_problem_list(editor);
            ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
        }
        ImGui::TextUnformatted(editor.message.empty() ? "Ready" : editor.message.c_str());
        const std::string film = std::to_string(editor.scene.width) + " x " + std::to_string(editor.scene.height) + ",  " +
                                 std::to_string(std::lround(editor.scene.frames_per_second)) + " frames per second,  " + key_text(key_of(editor, command("search"))) + " to search";
        to_the_right(ImGui::CalcTextSize(film.c_str()).x);
        ImGui::TextDisabled("%s", film.c_str());
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void show_controls(Editor& editor) {
    if (!editor.controls_open) return;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 38, ImGui::GetMainViewport()->WorkSize.y * 0.85f), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("Help", &editor.controls_open, ui::floating)) {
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
                                 {"Ctrl+click", "Select more things, or more regions. With Shift: whole countries"},
                                 {"Ctrl+drag", "Draw a box around what you want to select"},
                                 {"Right-click", "Everything you can do with it, or there"},
                                 {"Drag", "Move what is selected"},
                                 {"Scroll", "Zoom the camera"},
                                 {"Drag with the right button", "Move the camera"},
                                 {"Double-click a path", "Add a point. Ctrl+click removes one"}});
        table("A war in two clicks", {{"1. Ctrl+click", "Select a region of each country"},
                                      {"2. Right-click one", "And choose who attacks it"}});
        table("In the timeline", {{"Drag a key or a bar", "Moves it. It jumps to other keys and to the red line; hold Alt to stop that"},
                                  {"Escape while dragging", "Puts it back"},
                                  {"Shift+click, Ctrl+click", "Select more keys, or draw a box around them"},
                                  {"Double-click a row", "Add a key there"},
                                  {"Alt+Left, Alt+Right", "Move the selected keys by one frame"},
                                  {"Ctrl+scroll", "Zoom. Drag with the middle button, or Shift+scroll, to move"},
                                  {"Copy, paste, delete, select all", "Work on the keys while the timeline is active"},
                                  {"Look at what is selected", "Shows the whole film here"}});
        table("How to animate", {{"1. Add", "Put something on the board or on the screen"},
                                 {"2. Go to a frame", "Drag the red line in the timeline"},
                                 {"3. Click a diamond", "In the Inspector: it adds a key"},
                                 {"4. Go on and move it", "The next key is made by itself"}});
        show_hotkey_help(editor);
    }
    ImGui::End();
}
