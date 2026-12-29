#include <imgui.h>
#include <strings.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

#include "editor/commands.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"

using warera::ApiClient;
using warera::json;
using warera::KeyInfo;

namespace {

// Public questions are answered even with a wrong key, so only a private one shows if a key works.
void test_key(const ApiClient& api) {
    try {
        api.call("transaction.getPaginatedTransactions", {{"limit", 1}});
    } catch (const warera::ApiError& error) {
        if (error.status == 401) throw std::runtime_error("the server does not accept this key");
        throw;
    }
}

// Whose key it is, so that the right one can be picked by itself later.
void find_owner(KeyInfo& info, const std::string& player_name) {
    const ApiClient api;
    const json found = api.call("search.searchAnything", {{"searchText", player_name}});
    std::vector<json> questions;
    for (const json& id : found.value("userIds", json::array())) questions.push_back({{"userId", id}});
    const auto lower = [](std::string text) {
        std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    };
    for (const json& player : api.call_many("user.getUserLite", questions)) {
        if (!player.is_object() || lower(player.value("username", "")) != lower(player_name)) continue;
        info.player_id = player.at("_id");
        info.unit_id = player.value("mu", "");
        return;
    }
    throw std::runtime_error("there is no player called " + player_name);
}

// Returns a message for the user.
std::string add_key(std::string name, std::string player_name, std::string secret) {
    struct Wiper {
        std::string& text;
        ~Wiper() { explicit_bzero(text.data(), text.size()); }  // do not leave the key lying in memory
    } wiper{secret};
    KeyInfo info{.id = {}, .name = std::move(name), .player_id = {}, .unit_id = {}};
    if (!player_name.empty()) find_owner(info, player_name);
    test_key(ApiClient(secret));
    save_key(info, secret);
    return "\"" + info.name + "\" works, and is saved in the system keyring.";
}

void show_new_key(Editor& editor) {
    SettingsWindow& window = editor.settings_window;
    ImGui::SeparatorText("New key");
    ImGui::InputText(ui::field("Name"), window.name, sizeof window.name);
    ImGui::SetItemTooltip("Anything that tells you which key this is");
    ImGui::InputText(ui::field("Player (optional)"), window.player, sizeof window.player);
    ImGui::SetItemTooltip("Whose key it is. The editor then picks it by itself for this player and their unit");
    ImGui::InputText(ui::field("Key"), window.secret, sizeof window.secret, ImGuiInputTextFlags_Password);

    const bool same_name = std::ranges::find(editor.keys.list, std::string(window.name), &KeyInfo::name) != editor.keys.list.end();
    ImGui::BeginDisabled(window.job.running() || same_name || window.name[0] == '\0' || window.secret[0] == '\0');
    if (ui::main_button("Test and save")) {
        window.message.clear();
        window.job.start([name = std::string(window.name), player = std::string(window.player),
                          secret = std::string(window.secret)]() mutable {
            return add_key(std::move(name), std::move(player), std::move(secret));
        });
        explicit_bzero(window.secret, sizeof window.secret);
    }
    ImGui::EndDisabled();
    if (same_name) ImGui::TextDisabled("There already is a key with this name.");
    ImGui::TextWrapped("You can make a key in the game, under Settings, API Tokens. "
                       "It is sent only to api2.warera.io and is never written in a project.");
}

// Quick or beautiful. The film itself always has every pixel.
void show_preview_settings(Settings& settings) {
    ImGui::SeparatorText("Interface");
    show_interface_size();
    ImGui::SeparatorText("How the preview is drawn");
    ImGui::BeginGroup();
    const auto preset = [&](const char* name, const char* about, int quality, int playing, int rate, bool all) {
        if (ImGui::Button(name)) {
            settings.quality = quality;
            settings.quality_playing = playing;
            settings.frames_per_second = rate;
            settings.view = {};
            if (!all) settings.view.clouds = settings.view.night = settings.view.city_lights = settings.view.trails = settings.view.sea_lines = settings.view.shaking = false;
        }
        ImGui::SetItemTooltip("%s", about);
        ImGui::SameLine();
    };
    preset("Beautiful", "Everything, exactly like the film", 1, 1, 0, true);
    preset("Balanced", "Everything, but less sharp while it plays", 1, 2, 30, true);
    preset("Fast", "For a big film or a slow computer", 1, 3, 30, false);
    ImGui::EndGroup();
    const auto quality = [](const char* name, int& value) {
        int chosen = value - 1;
        if (ImGui::Combo(ui::field(name), &chosen, "Full\0Half\0A third\0")) value = chosen + 1;
    };
    quality("Sharpness", settings.quality);
    quality("While playing", settings.quality_playing);
    constexpr int rates[]{0, 60, 30, 24, 15};
    const auto rate_name = [](int rate) { return rate == 0 ? std::string("As many as possible") : std::to_string(rate) + " a second"; };
    if (ImGui::BeginCombo(ui::field("Pictures while playing"), rate_name(settings.frames_per_second).c_str())) {
        for (const int rate : rates) if (ImGui::Selectable(rate_name(rate).c_str(), rate == settings.frames_per_second)) settings.frames_per_second = rate;
        ImGui::EndCombo();
    }
    ImGui::Checkbox("Show how long a picture takes", &settings.show_meter);
    ImGui::SeparatorText("What the preview shows");
    animation::ViewOptions& view = settings.view;
    const std::pair<const char*, bool*> switches[]{{"Clouds", &view.clouds}, {"Night", &view.night}, {"City lights", &view.city_lights}, {"Tracks, dust and smoke", &view.trails}, {"Shaking", &view.shaking}, {"Buildings", &view.buildings}, {"Names on the map", &view.names}, {"Sea routes", &view.sea_lines}, {"Damage numbers", &view.damage_numbers}};
    if (ImGui::BeginTable("switches", 2)) {
        for (const auto& [name, on] : switches) {
            ImGui::TableNextColumn();
            ImGui::Checkbox(name, on);
        }
        ImGui::EndTable();
    }
    ImGui::Checkbox("Leave them out of the exported film too", &settings.view_in_film);
    ui::hint("Without this, the film has everything, whatever you switch off here.");
}

void show_api_keys(Editor& editor) {
    SettingsWindow& window = editor.settings_window;
    if (editor.keys.reading.running()) ImGui::TextDisabled("Reading the keyring...");
    else if (!editor.keys.reading.error.empty()) ImGui::TextWrapped("%s", editor.keys.reading.error.c_str());
    else if (editor.keys.list.empty()) ImGui::TextDisabled("None yet. Without a key you still get everything that is public.");

    ImGui::BeginDisabled(window.job.running());
    if (ImGui::BeginTable("keys", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        for (const KeyInfo& key : editor.keys.list) {
            ImGui::PushID(key.id.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(key.name.c_str());
            ImGui::TableNextColumn();
            ImGui::TextDisabled(key.player_id.empty() ? "chosen by hand" : "linked to a player");
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Test")) {
                window.message.clear();
                window.job.start([key] {
                    test_key(ApiClient(warera::load_key(key.id)));
                    return "\"" + key.name + "\" works.";
                });
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Forget")) ImGui::OpenPopup("forget");
            if (ImGui::BeginPopup("forget")) {
                ImGui::Text("Remove \"%s\" from this computer?", key.name.c_str());
                if (ImGui::Button("Remove")) {
                    window.message.clear();
                    window.job.start([key] {
                        warera::forget_key(key.id);
                        return "\"" + key.name + "\" is removed from this computer.";
                    });
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();

    show_new_key(editor);
    if (window.job.running()) ImGui::TextDisabled("One moment...");
    if (!window.job.error.empty()) ImGui::TextWrapped("That did not work: %s", window.job.error.c_str());
    ImGui::TextWrapped("%s", window.message.c_str());
}

}  // namespace


void read_keys(Editor& editor) {
    if (!editor.keys.asked) editor.keys.reading.start([] { return warera::list_keys(); });
    editor.keys.asked = true;
}

void show_interface_size() {
    constexpr int sizes[]{80, 90, 100, 115, 130, 150, 175, 200};
    if (!ImGui::BeginCombo(ui::field("Size of text"), (std::to_string(static_cast<int>(std::lround(ui::size() * 100))) + "%").c_str())) return;
    for (const int size : sizes) {
        if (ImGui::Selectable((std::to_string(size) + "%").c_str(), std::lround(ui::size() * 100) == size)) ui::set_size(static_cast<float>(size) / 100);
    }
    ImGui::EndCombo();
}

void show_settings(Editor& editor) {
    if (auto keys = editor.keys.reading.poll()) editor.keys.list = std::move(*keys);
    SettingsWindow& window = editor.settings_window;
    if (auto message = window.job.poll()) {
        window.message = *message;
        editor.keys.asked = false;  // the list has changed
    }
    if (!editor.settings_open) return;
    if (!editor.keys.reading.running()) read_keys(editor);

    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, 0), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("Settings", &editor.settings_open, ui::floating)) {
        if (ImGui::BeginTabBar("parts")) {
            if (ImGui::BeginTabItem("Preview")) {
                show_preview_settings(editor.settings);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Sizes")) {
                show_size_settings(editor);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Hotkeys")) {
                show_hotkey_settings(editor);
                ImGui::EndTabItem();
            } else {
                editor.changing_hotkey.clear();
            }
            if (ImGui::BeginTabItem("API keys")) {
                show_api_keys(editor);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    if (!editor.settings_open) editor.changing_hotkey.clear();
}

