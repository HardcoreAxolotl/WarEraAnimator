// The part of the World window that turns the game's own news into captures.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "editor/editor.hpp"
#include "editor/ui.hpp"

using animation::MapLayer;

namespace {

void use_history(Editor& editor, const animation::WarHistory& history) {
    HistoryWindow& window = editor.history_window;
    MapLayer& map = editor.scene.map;
    const double until = animation::seconds_of(editor.assets.world->updated), since = until - window.asked_days * 86400.0;
    const int start = window.start, end = window.end > window.start ? window.end : editor.scene.length;
    // A capture that is still growing when the next one begins would look wrong, so many of them are quick.
    const auto length = static_cast<std::int32_t>(std::clamp(0.4 * editor.scene.frames_per_second, 4.0, 24.0));
    map.start_owners = history.start;
    map.captures.clear();
    for (const animation::OwnerMove& move : history.moves) {
        const double part = (move.time - since) / std::max(1.0, until - since);
        const auto done = static_cast<std::int32_t>(std::lround(std::lerp(start, end, std::clamp(part, 0.0, 1.0))));
        map.captures.push_back({.frame = std::max(0, done - length), .length = length, .region = move.region, .owner = move.owner});
    }
    map.calendar = {.shown = true, .with_hour = window.asked_days <= 3, .from = since, .to = until, .start = start, .end = end};
    map.battles = false;  // those are the battles of today
    editor.forget_selection();
    editor.go_to(start);
    editor.message = std::to_string(history.moves.size()) + " changes of land. " + std::to_string(history.unclear) + " of them were not in the news, so their day is a guess";
}

}  // namespace

void show_history(Editor& editor) {
    HistoryWindow& window = editor.history_window;
    MapLayer& map = editor.scene.map;
    if (const auto history = window.download.poll()) {
        // Another map can have been chosen in the meantime.
        if (window.world == editor.assets.world->name) use_history(editor, *history);
        else editor.message = "Not used: the history belongs to another map";
    }
    ui::hint("Plays what really happened on the map, until the moment this world was pulled. It replaces the captures and the changed land of this film.");
    ImGui::SliderFloat(ui::field("The last"), &window.days, 1.0f, 60.0f, "%.0f days", ImGuiSliderFlags_AlwaysClamp);
    int range[2]{window.start, window.end > window.start ? window.end : editor.scene.length};
    if (ImGui::DragInt2(ui::field("From, to"), range, 0.5f, 0, 100000)) {
        window.start = std::max(0, range[0]);
        window.end = std::max(window.start + 1, range[1]);
    }
    ImGui::SetItemTooltip("In which frames of the film it happens");
    ImGui::BeginDisabled(window.download.running());
    if (ui::wide_button("Play the real history")) {
        window.world = editor.assets.world->name;
        window.asked_days = std::round(window.days);
        window.download.start([world = editor.assets.world, days = window.asked_days] { return warera::download_history(*world, days); });
    }
    ImGui::EndDisabled();
    if (window.download.running()) ImGui::TextDisabled("Reading the news...");
    if (!window.download.error.empty()) ui::problem(window.download.error.c_str());
    if (map.calendar.to <= 0) return;
    ImGui::Checkbox("Show the date", &map.calendar.shown);
    ImGui::SameLine();
    ImGui::BeginDisabled(!map.calendar.shown);
    ImGui::Checkbox("and the hour", &map.calendar.with_hour);
    ImGui::EndDisabled();
}
