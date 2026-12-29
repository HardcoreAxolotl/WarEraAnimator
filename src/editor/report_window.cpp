// "Report an issue": what went wrong, with a picture of the window and a copy of the project.
#include <SDL3/SDL.h>
#include <imgui.h>

#include <cstdio>
#include <ctime>
#include <exception>
#include <string>

#include "editor/editor.hpp"
#include "editor/report.hpp"
#include "editor/ui.hpp"

static std::string time_now(const char* format) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char text[64];
    std::strftime(text, sizeof text, format, &local);
    return text;
}

static Report make_report(const Editor& editor) {
    const ReportWindow& window = editor.report_window;
    Report report{.text = window.text, .facts = {}, .project = window.with_project ? &editor.scene : nullptr, .picture = window.with_picture ? window.picture : ""};
    const animation::Scene& scene = editor.scene;
    std::string selected = "nothing";
    if (const animation::Object* object = scene.find(editor.selected_object)) selected = std::string(animation::shape_names[static_cast<std::size_t>(object->shape)]) + " \"" + object->name + "\"";
    if (const animation::Group* group = scene.find_group(editor.selected_object)) selected = std::to_string(group->count) + " x " + group->unit + " \"" + group->name + "\"";
    report.facts = {{"Editor", editor_version},
                    {"Time", time_now("%Y-%m-%d %H:%M:%S")},
                    {"Map", scene.map.world.empty() ? "none" : scene.map.world},
                    {"Frame", std::to_string(editor.whole_frame()) + " of " + std::to_string(scene.length)},
                    {"Selected", selected},
                    {"Last message", editor.message.empty() ? "none" : editor.message}};
    return report;
}

static void open_folder(const std::filesystem::path& folder) { SDL_OpenURL(("file://" + folder.string()).c_str()); }

void show_report(Editor& editor) {
    ReportWindow& window = editor.report_window;
    if (!window.open) return;
    const std::filesystem::path folder = editor.data_folder / "issues";
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, 0), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("Report an issue", &window.open, ui::floating)) {
        if (window.saved_in.empty()) {
            ImGui::TextUnformatted("What went wrong? What did you expect?");
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::InputTextMultiline("##text", window.text, sizeof window.text, ImVec2(-FLT_MIN, ImGui::GetFontSize() * 9), ImGuiInputTextFlags_WordWrap);
            ImGui::BeginDisabled(window.picture.empty());
            ImGui::Checkbox("With a picture of the editor, from before this window opened", &window.with_picture);
            ImGui::EndDisabled();
            ImGui::Checkbox("With a copy of the project", &window.with_project);
            ImGui::BeginDisabled(window.text[0] == '\0');
            if (ui::main_button("Save the report")) {
                try {
                    const Report report = make_report(editor);
                    window.saved_in = write_report(report, folder, time_now("%Y-%m-%d %H-%M-%S"));
                    window.saved_text = to_text(report);
                    window.page = new_issue_page(report);
                    window.text[0] = '\0';
                    window.error.clear();
                } catch (const std::exception& error) {
                    window.error = error.what();
                }
            }
            ImGui::EndDisabled();
            if (!window.error.empty()) ui::problem(window.error.c_str());
            ui::hint("It is saved on this computer. After that you can choose to put it on GitHub.");
            if (ImGui::TextLink("See the known issues")) SDL_OpenURL(issues_page);
        } else {
            ImGui::TextUnformatted("Saved. Thank you!");
            ui::hint(window.saved_in.string().c_str());
            ui::hint("Everybody can read what is on GitHub. The picture and the project stay here: drag them into the page yourself if you want them there.");
            if (ui::main_button("Put it on GitHub")) SDL_OpenURL(window.page.c_str());
            ImGui::SetItemTooltip("Opens the page for a new issue with your words in it. You can read it before you send it");
            ImGui::SameLine();
            if (ImGui::Button("Open its folder")) open_folder(window.saved_in);
            ImGui::SameLine();
            if (ImGui::Button("Copy the text")) ImGui::SetClipboardText(window.saved_text.c_str());
            ImGui::SameLine();
            if (ImGui::Button("Close")) window.open = false;
        }
    }
    ImGui::End();
}

void start_report(Editor& editor) {
    if (editor.report_window.open) return;
    editor.report_window.saved_in.clear();
    editor.report_window.picture.clear();
    editor.report_window.wait = 2;  // the menu has to be gone from the picture
}
