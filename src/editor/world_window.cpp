#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::Capture;
using animation::MapLayer;

namespace {

std::filesystem::path worlds_folder(const Editor& editor) { return editor.data_folder / "worlds"; }

void list_worlds(Editor& editor) {
    editor.world_window.saved.clear();
    std::error_code ignored;  // the folder is not there before the first download
    for (const auto& file : std::filesystem::directory_iterator(worlds_folder(editor), ignored)) {
        if (file.path().extension() == ".json") editor.world_window.saved.push_back(file.path().filename().string());
    }
    std::ranges::sort(editor.world_window.saved, std::ranges::greater{});  // newest first
    editor.world_window.listed = true;
}

void show_download(Editor& editor) {
    WorldWindow& window = editor.world_window;
    ImGui::BeginDisabled(window.download.running());
    if (ui::wide_button("Pull the world as it is now")) {
        pull_world(editor);
    }
    ImGui::EndDisabled();
    if (window.download.running()) ImGui::TextDisabled("Asking War Era's server...");
    if (!window.download.error.empty()) ui::problem(("Not pulled: " + window.download.error).c_str());

    const std::string& current = editor.scene.map.world;
    // "world 2026-12-29 12-14-13.json" is shown as its date and time.
    const auto date = [](std::string name) {
        if (name.starts_with("world ")) name.erase(0, 6);
        if (name.ends_with(".json")) name.erase(name.size() - 5);
        return name;
    };
    if (ImGui::BeginCombo(ui::field("World"), current.empty() ? "(none)" : date(current).c_str())) {
        if (ImGui::Selectable("(none)", current.empty())) {
            editor.scene.map.world.clear();
            window.wants_map = false;
        }
        for (const std::string& name : window.saved) {
            if (ImGui::Selectable(date(name).c_str(), name == current)) use_world(editor, name);
        }
        ImGui::EndCombo();
    }
}

void show_paint(Editor& editor) {
    WorldWindow& window = editor.world_window;
    const MapLayer& map = editor.scene.map;
    ImGui::Checkbox("Paint regions", &window.paint);
    ImGui::SetItemTooltip("Click or drag over regions in the preview to give them to a country");
    if (window.paint) {
        show_country_choice(editor, "New owner", window.new_owner, "No country");
        show_when(editor);
    } else {
        ui::hint("Click a country in the preview to change it in the Inspector. Click it again, or double-click, for one region.");
    }
    ImGui::TextDisabled("%d changed from the start, %d captures", static_cast<int>(map.start_owners.size()),
                        static_cast<int>(map.captures.size()));
}

}  // namespace

bool show_country_choice(Editor& editor, const char* label, std::string& chosen, const char* nobody) {
    const std::string shown = chosen.empty() ? nobody : country_film_name(*editor.assets.world, editor.scene.map, chosen);
    if (label[0] == '#') ImGui::SetNextItemWidth(-FLT_MIN);
    else label = ui::field(label);
    if (!ImGui::BeginCombo(label, shown.c_str(), ImGuiComboFlags_HeightLarge)) return false;
    static ImGuiTextFilter filter;
    if (ImGui::IsWindowAppearing()) {
        filter.Clear();
        ImGui::SetKeyboardFocusHere();
    }
    filter.Draw("##filter", -FLT_MIN);
    bool changed = false;
    if (filter.PassFilter("No country") && ImGui::Selectable("No country", chosen.empty())) {
        chosen.clear();
        changed = true;
    }
    for (const warera::Country& country : editor.assets.world->countries) {
        const std::string name = country_film_name(*editor.assets.world, editor.scene.map, country.id);
        if (!filter.PassFilter(name.c_str())) continue;
        ImGui::PushID(country.id.c_str());
        ui::color_dot(ImGui::ColorConvertFloat4ToU32({country.color.fR, country.color.fG, country.color.fB, 1}));
        if (ImGui::Selectable(name.c_str(), chosen == country.id)) {
            chosen = country.id;
            changed = true;
        }
        ImGui::PopID();
    }
    ImGui::EndCombo();
    return changed;
}

void pull_world(Editor& editor) {
    editor.world_window.download.start(
        [folder = worlds_folder(editor)] { return download_world(warera::ApiClient(), folder); });
}

void use_world(Editor& editor, const std::string& name) {
    MapLayer& map = editor.scene.map;
    map.world = name;
    map.shown = true;
    editor.world_window.wants_map = false;
}

void update_world(Editor& editor) {
    WorldWindow& window = editor.world_window;
    if (!window.listed) list_worlds(editor);
    // The map that comes by itself is not something the user changed: do not ask to save it, or to undo it.
    const bool untouched = editor.scene == editor.saved_scene;
    const auto name = window.download.poll();
    if (name) {
        list_worlds(editor);
        // A project that was opened in the meantime keeps its own map.
        if (!std::exchange(window.automatic, false) || editor.project_file.empty()) use_world(editor, *name);
        editor.message = "Pulled " + *name;
    } else if (window.automatic && editor.assets.world && !window.download.running()) {
        window.automatic = false;
        if (editor.assets.world->is_old && editor.project_file.empty()) {
            pull_world(editor);
            window.automatic = true;
        }
    } else if (window.wants_map && !window.saved.empty()) {
        use_world(editor, window.saved.front());
        window.automatic = true;
    } else if (window.wants_map && window.download.error.empty()) {
        pull_world(editor);
    }
    if (untouched && editor.project_file.empty() && editor.scene != editor.saved_scene) {
        editor.saved_scene = editor.scene;
        editor.history = animation::History(editor.scene);
    }

    // Undo, or opening a project, can ask for another world than the one in memory.
    // A project file is only trusted with a file name, not with a path to somewhere else.
    const std::string wanted = std::filesystem::path(editor.scene.map.world).filename().string();
    if (wanted == window.tried) return;
    window.tried = wanted;
    editor.assets.world = nullptr;
    editor.map_choice = {};
    if (wanted.empty()) return;
    try {
        editor.assets.world = warera::load_world(worlds_folder(editor) / wanted);
    } catch (const std::exception& error) {
        editor.message = "No map: " + std::string(error.what());
    }
}

void give_region(Editor& editor, const std::string& region, const std::string& owner) {
    const warera::World& world = *editor.assets.world;
    const int index = world.region_index(region);
    if (index < 0) return;
    const std::string& original = world.regions[static_cast<std::size_t>(index)].owner;
    MapLayer& map = editor.scene.map;

    if (!editor.world_window.as_capture) {
        if (owner == original) map.start_owners.erase(region);
        else map.start_owners[region] = owner;
        return;
    }
    editor.go_to(editor.frame);
    const std::int32_t frame = editor.whole_frame();
    const std::int32_t length = editor.world_window.capture_length;
    for (Capture& capture : map.captures) {
        if (capture.region == region && capture.frame <= frame && frame < capture.frame + std::max(1, capture.length)) {
            capture.owner = owner;  // it is being captured right now: only change by whom
            return;
        }
    }
    if (map.owner_at(region, original, frame) == owner) return;
    map.captures.push_back({.frame = frame, .length = length, .region = region, .owner = owner});
}

void show_world(Editor& editor) {
    if (ImGui::Begin("World")) {
        show_download(editor);
        if (!editor.assets.world) {
            ImGui::TextWrapped("%s", editor.scene.map.world.empty()
                                         ? "Pull the world, or choose one you already have, to put the map behind your film."
                                         : "This world file is not on this computer. Pull the world again, or choose another one.");
        } else {
            MapLayer& map = editor.scene.map;
            if (ui::section("Cameras")) show_cuts(editor);
            if (ui::section("Change the land")) show_paint(editor);
            if (ui::section("Day and night", false)) {
                animation::Night& night = map.night;
                ImGui::Checkbox("It gets dark", &night.on);
                ImGui::SetItemTooltip("Night goes over the map from east to west");
                ImGui::BeginDisabled(!night.on);
                ImGui::SliderFloat(ui::field("First hour"), &night.hour, 0.0f, 24.0f, "%.1f in London", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat(ui::field("Speed"), &night.speed, 0.0f, 24.0f, night.speed <= 0 ? "the sun stands still" : "%.1f hours a second", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
                ImGui::Checkbox("City lights", &night.lights);
                ImGui::EndDisabled();
            }
            if (ui::section("Real history", false)) show_history(editor);
            if (ui::section("What the map shows")) {
                ImGui::Checkbox("Show the map", &map.shown);
                ImGui::BeginDisabled(!map.shown);
                // Two next to each other when there is room.
                const float half = ImGui::GetContentRegionAvail().x / 2;
                const bool two = half > ImGui::GetFontSize() * 10;
                int number = 0;
                const auto choice = [&](const char* name, bool& on, const char* more = nullptr) {
                    if (two && number++ % 2 == 1) ImGui::SameLine(ImGui::GetCursorStartPos().x + half);
                    ImGui::Checkbox(name, &on);
                    if (more) ImGui::SetItemTooltip("%s", more);
                };
                const std::string battles = std::to_string(editor.assets.world->battles.size()) + " battles were being fought when this world was pulled";
                choice("Country names", map.country_names);
                choice("Region names", map.region_names, "They take over from the country names when the camera comes near");
                choice("Capitals", map.capitals);
                choice("Buildings", map.details, "Buildings and resources, above the region names");
                choice("Cut-off land", map.cut_off_land, "Dots on land that cannot reach its country's capital, like in the game");
                choice("Sea routes", map.sea_lines, "The grid, and the lines over the sea");
                choice("Clouds", map.clouds, "And dark corners");
                choice("Battles", map.battles, battles.c_str());
                choice("Battle cards", map.battle_cards, "The rounds, points and damage of these battles, from when the world was pulled. Come closer to see more of them");
                ImGui::BeginDisabled(!map.battles || !map.battle_cards);
                if (ui::wide_button("Make the cards in the picture my own")) own_all_cards(editor);
                ImGui::SetItemTooltip("Then you can change them like every other battle card. To change only one, click it in the preview");
                ImGui::EndDisabled();
                ImGui::EndDisabled();
                const auto& all = editor.assets.world->battles;
                if (map.battles && map.battle_cards && !all.empty() && std::ranges::all_of(all, [](const warera::Battle& battle) { return battle.card.rounds.empty(); })) {
                    ui::hint("This world was saved without the numbers of its battles, so there are no cards. Pull the world again to get them.");
                }
                ImGui::SliderFloat(ui::field("Size of things"), &map.things, 0.1f, 5.0f, "%.2f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("Of all units, players and other things that stand on the board. The board itself stays the same");
            }
        }
    }
    ImGui::End();
}
