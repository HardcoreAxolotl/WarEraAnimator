// The sounds in the timeline: loading their files, and changing the selected one.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "editor/ui.hpp"

using animation::Sound;
using animation::SoundKind;

namespace {

bool is_known(const Editor& editor, const std::string& file) { return file.empty() || editor.assets.sounds->contains(file) || editor.sounds.errors.contains(file); }

// How long the file is, in frames of the film.
std::int32_t length_of(const Editor& editor, const std::string& file, float skip) {
    const auto found = editor.assets.sounds->find(file);
    if (found == editor.assets.sounds->end()) return 0;
    const double seconds = static_cast<double>(found->second->size()) / 2 / animation::sound_rate - skip;
    return std::max(1, static_cast<std::int32_t>(std::lround(seconds * editor.scene.frames_per_second)));
}

}  // namespace

bool is_sound_file(const std::filesystem::path& file) {
    std::string type = file.extension().string();
    std::ranges::transform(type, type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    constexpr std::string_view known[]{".wav", ".mp3", ".ogg", ".opus", ".flac", ".m4a", ".aac"};
    return std::ranges::contains(known, type);
}

void update_sounds(Editor& editor) {
    Sounds& sounds = editor.sounds;
    if (auto samples = sounds.loading.poll()) {
        // The export uses the old list on another thread, so a change makes a new one.
        auto all = *editor.assets.sounds;
        all[sounds.file] = std::move(*samples);
        editor.assets.sounds = std::make_shared<const std::map<std::string, std::shared_ptr<const animation::Samples>>>(std::move(all));
        for (Sound& sound : editor.scene.sounds) {  // a new one plays until its end
            if (sound.file == sounds.file && sound.end <= sound.start + 1) sound.end = sound.start + length_of(editor, sound.file, sound.skip);
        }
    } else if (!sounds.loading.running() && !sounds.loading.error.empty()) {
        sounds.errors[sounds.file] = std::exchange(sounds.loading.error, "");
        editor.message = std::filesystem::path(sounds.file).filename().string() + ": " + sounds.errors[sounds.file];
    }
    if (!sounds.loading.running()) {
        for (const Sound& sound : editor.scene.sounds) {
            if (is_known(editor, sound.file)) continue;
            sounds.file = sound.file;
            std::filesystem::path file = sound.file;
            std::error_code ignored;
            // A project from another computer can bring its sounds along in the same folder.
            if (!std::filesystem::exists(file, ignored)) file = editor.project_file.parent_path() / file.filename();
            sounds.loading.start([file] { return read_sound(file); });
            break;
        }
    }
    sounds.player.update(editor.scene, editor.assets, editor.playing, editor.frame);
    if (!sounds.player.error.empty() && !std::exchange(sounds.told, true)) editor.message = sounds.player.error;
}

bool sounds_ready(const Editor& editor) {
    return std::ranges::all_of(editor.scene.sounds, [&](const Sound& sound) { return is_known(editor, sound.file); });
}

void add_sound(Editor& editor, const std::filesystem::path& file) {
    editor.go_to(editor.frame);
    Sound& sound = editor.scene.sounds.emplace_back();
    sound.file = std::filesystem::absolute(file).string();
    editor.sounds.errors.erase(sound.file);
    sound.start = editor.whole_frame();
    sound.end = sound.start + std::max(1, length_of(editor, sound.file, 0));  // or 1, until the file is loaded
    editor.timeline.selected = {&sound.start, &sound.end};
    show_tab("Easing");
}

void show_sound(Editor& editor, Sound& sound) {
    ImGui::PushID(&sound);
    ImGui::TextWrapped("%s", std::filesystem::path(sound.file).filename().string().c_str());
    if (const auto error = editor.sounds.errors.find(sound.file); error != editor.sounds.errors.end()) {
        ui::problem(error->second.c_str());
        if (ImGui::SmallButton("Try again")) editor.sounds.errors.erase(error);
    }
    int kind = static_cast<int>(sound.kind);
    if (ImGui::Combo(ui::field("Kind"), &kind, animation::sound_kind_names.data(), static_cast<int>(animation::sound_kind_names.size()))) sound.kind = static_cast<SoundKind>(kind);
    ImGui::SetItemTooltip("Music and effects get quieter while a voice speaks");
    ImGui::SliderFloat(ui::field("Volume"), &sound.volume, 0.0f, 2.0f, "%.2f");
    int range[2]{sound.start, sound.end};
    if (ImGui::DragInt2(ui::field("From, to"), range, 0.25f, 0, 100000)) {
        sound.start = std::max(0, range[0]);
        sound.end = std::max(sound.start + 1, range[1]);
    }
    if (ImGui::DragFloat(ui::field("Leave out"), &sound.skip, 0.02f, 0.0f, 1800.0f, "first %.2f s", ImGuiSliderFlags_AlwaysClamp)) sound.skip = std::max(0.0f, sound.skip);
    ImGui::DragFloat(ui::field("Fade in"), &sound.fade_in, 0.02f, 0.0f, 60.0f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat(ui::field("Fade out"), &sound.fade_out, 0.02f, 0.0f, 60.0f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
    if (const std::int32_t length = length_of(editor, sound.file, sound.skip); length > 0 && ImGui::Button("Play the whole file")) sound.end = sound.start + length;
    ImGui::PopID();
}
